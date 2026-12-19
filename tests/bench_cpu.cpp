// CPU benchmark for the Anode engine: 512-sample blocks at 48 kHz (budget 10.67 ms per block).
//
//   bench_cpu [results-dir]
//
// Single thread, steady_clock per block, after a warm-up. Writes <results-dir>/cpu.json.

#include <algorithm>
#include <cmath>
#include <fstream>
#include <numeric>

#include "TestRig.h"
#include "thermion/Oversampler.h"

using namespace anode::dsp;
using namespace anode::test;

struct Scenario
{
    const char* name;
    EngineParams params;
    int notes;
};

int main (int argc, char** argv)
{
    const std::string resultsDir = argc > 1 ? argv[1] : ".";
    constexpr double sr = 48000.0;
    constexpr int block = 512;
    constexpr int measuredBlocks = 2000; // ~21 s of audio
    const double budgetMs = 1000.0 * block / sr;

    std::vector<Scenario> scenarios;

    {
        EngineParams p; // init patch: 1 osc, unison 1, LP24, Thermion 4x IIR
        p.osc[1].on = false;
        scenarios.push_back ({ "Init patch, 1 note", p, 1 });
        scenarios.push_back ({ "Init patch, 12 notes", p, 12 });
    }
    {
        EngineParams p = heavyParams (0, 0);
        p.thermionOn = false;
        scenarios.push_back ({ "Heavy 12 notes x (7+7 unison), Thermion off*", p, 12 });
    }
    {
        EngineParams p = heavyParams (1, 0);
        p.thMix = 0.0f;
        scenarios.push_back ({ "Heavy 12 notes, Thermion on, Mix 0 (asleep)", p, 12 });
    }
    scenarios.push_back ({ "Heavy 12 notes, Thermion 1x",       heavyParams (0, 0), 12 });
    scenarios.push_back ({ "Heavy 12 notes, Thermion 4x IIR",   heavyParams (1, 0), 12 });
    scenarios.push_back ({ "Heavy 12 notes, Thermion 4x FIR",   heavyParams (1, 1), 12 });
    scenarios.push_back ({ "Heavy 12 notes, Thermion 8x IIR",   heavyParams (2, 0), 12 });
    scenarios.push_back ({ "Heavy 12 notes, Thermion 8x FIR",   heavyParams (2, 1), 12 });
    {
        EngineParams p = heavyParams (2, 0);
        p.thMix = 0.5f;
        scenarios.push_back ({ "Heavy 12 notes, Thermion 8x IIR, Mix 0.5", p, 12 });
    }
    // the same heavy patch with plain oscillators (Warp Off: no 4x oscillator oversampling)
    for (int os : { -1, 2 })
    {
        EngineParams p = heavyParams (std::max (os, 0), 0);
        for (auto& o : p.osc) o.warpMode = 0;
        p.slots[4] = {}; // the mod wheel -> B Warp slot has nothing to modulate
        p.thermionOn = os >= 0;
        scenarios.push_back ({ os < 0 ? "Heavy, Warp Off (plain osc), Thermion off" : "Heavy, Warp Off (plain osc), Thermion 8x IIR", p, 12 });
    }

    const std::string cpu = cpuName();
    std::printf ("Anode CPU benchmark - %s, %d-sample blocks @ %.0f Hz (budget %.3f ms), %d blocks per scenario\n",
                 cpu.c_str(), block, sr, budgetMs, measuredBlocks);
    std::printf ("%-48s %9s %9s %9s %8s\n", "scenario", "mean ms", "p99 ms", "max ms", "% budget");

    std::ofstream json (resultsDir + "/cpu.json");
    json << "{\n  \"cpu\": \"" << cpu << "\",\n  \"sample_rate\": " << sr << ",\n  \"block\": " << block
         << ",\n  \"budget_ms\": " << budgetMs << ",\n  \"blocks\": " << measuredBlocks << ",\n  \"scenarios\": [\n";

    for (size_t s = 0; s < scenarios.size(); ++s)
    {
        const auto& sc = scenarios[s];
        Rig rig (sr, 0, 2);
        rig.prepare (sc.params);

        std::vector<float> L (block), R (block);
        std::vector<MidiEvent> notes;
        for (int k = 0; k < sc.notes; ++k)
            notes.push_back (noteOn (48 + 3 * k, 0.8f));
        rig.engine->process (L.data(), R.data(), block, notes.data(), static_cast<int> (notes.size()), {});

        Transport t;
        t.playing = true;
        for (int b = 0; b < 200; ++b) // warm-up
            rig.engine->process (L.data(), R.data(), block, nullptr, 0, t);

        std::vector<double> ms (measuredBlocks);
        float sink = 0.0f;
        for (int b = 0; b < measuredBlocks; ++b)
        {
            t.ppq += block / sr * 2.0;
            const auto t0 = std::chrono::steady_clock::now();
            rig.engine->process (L.data(), R.data(), block, nullptr, 0, t);
            const auto t1 = std::chrono::steady_clock::now();
            ms[static_cast<size_t> (b)] = std::chrono::duration<double, std::milli> (t1 - t0).count();
            sink += L[0];
        }

        const double mean = std::accumulate (ms.begin(), ms.end(), 0.0) / ms.size();
        std::vector<double> sorted = ms;
        std::sort (sorted.begin(), sorted.end());
        const double p99 = sorted[static_cast<size_t> (0.99 * (sorted.size() - 1))];
        const double mx = sorted.back();

        std::printf ("%-48s %9.3f %9.3f %9.3f %7.1f%%   (voices %d)%s\n", sc.name, mean, p99, mx, 100.0 * mean / budgetMs,
                     rig.engine->getActiveVoiceCount(), sink == 12345.0f ? "!" : "");

        json << (s == 0 ? "" : ",\n") << "    {\"name\": \"" << sc.name << "\", \"mean_ms\": " << mean << ", \"p99_ms\": " << p99
             << ", \"max_ms\": " << mx << ", \"budget_pct\": " << 100.0 * mean / budgetMs << "}";
    }

    // The phase-matched dry path (IIR modes) on its own: one extra stereo up / down round trip
    // through the same half-band IIR cascade, in the engine's 16-sample chunks.
    json << "\n  ],\n  \"dry_match_round_trip\": [\n";
    std::printf ("\nPhase-matched dry path alone (stereo IIR up + down, 512 samples in 16-sample chunks):\n");
    for (int factor : { 4, 8 })
    {
        apd::Oversampler os[2];
        for (auto& o : os) { o.configure ({ factor, apd::OversamplingFilter::lowLatencyIir }); o.reset(); }
        std::vector<double> in (16), high (16 * 8);
        for (int i = 0; i < 16; ++i) in[static_cast<size_t> (i)] = std::sin (0.1 * i);
        double sink2 = 0.0;
        auto run = [&]
        {
            for (int c = 0; c < block / 16; ++c)
                for (auto& o : os) { o.up (in.data(), 16, high.data()); o.down (high.data(), 16); sink2 += high[0]; }
        };
        for (int w = 0; w < 200; ++w) run();
        const int reps = 20000;
        const auto t0 = std::chrono::steady_clock::now();
        for (int r = 0; r < reps; ++r) run();
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / reps;
        std::printf ("  %dx IIR: %.4f ms per block = %.2f%% of the budget%s\n", factor, ms, 100.0 * ms / budgetMs, sink2 == 1.2345 ? "!" : "");
        json << (factor == 4 ? "" : ",\n") << "    {\"factor\": " << factor << ", \"mean_ms\": " << ms << ", \"budget_pct\": " << 100.0 * ms / budgetMs << "}";
    }
    json << "\n  ]\n}\n";
    std::printf ("* Thermion off / Mix 0: the tube, tape and oversampler sleep; only the latency-aligned dry delay runs.\n");
    return 0;
}
