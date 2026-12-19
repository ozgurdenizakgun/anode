// Headless tests for the Anode DSP core. No JUCE involved.
//
//   dsp_tests [results-dir]
//
// Writes <results-dir>/aliasing.json for plot_results.py. Exit code 0 only if every check passes.

#include <atomic>
#include <cstdlib>
#if defined (_MSC_VER)
 #include <malloc.h> // _aligned_malloc / _aligned_free
#endif
#include <fstream>
#include <functional>
#include <new>
#include <thread>

#include "WavetableCache.h"

#include "TestRig.h"

//==================================================================================================
// Allocation counter: replaces the global operator new / delete for this binary. It sees every
// C++ allocation (std::vector, make_unique, std::function ...). Direct malloc() calls are not
// counted - the DSP code contains none (grep -n "malloc\|calloc\|realloc" src/dsp is empty).

static std::atomic<long> gAllocations { 0 };
static std::atomic<bool> gCountAllocations { false };

static void* countedAlloc (std::size_t size)
{
    if (gCountAllocations.load (std::memory_order_relaxed))
        gAllocations.fetch_add (1, std::memory_order_relaxed);
    if (void* p = std::malloc (size != 0 ? size : 1))
        return p;
    throw std::bad_alloc();
}

static void* countedAlignedAlloc (std::size_t size, std::align_val_t align)
{
    if (gCountAllocations.load (std::memory_order_relaxed))
        gAllocations.fetch_add (1, std::memory_order_relaxed);
    const std::size_t alignment = std::max (sizeof (void*), static_cast<std::size_t> (align));
   #if defined (_MSC_VER)
    // MSVC has no posix_memalign, and its aligned blocks must be freed with _aligned_free
    if (void* p = _aligned_malloc (size != 0 ? size : 1, alignment))
        return p;
    throw std::bad_alloc();
   #else
    void* p = nullptr;
    if (posix_memalign (&p, alignment, size != 0 ? size : 1) != 0)
        throw std::bad_alloc();
    return p;
   #endif
}

static void alignedFree (void* p) noexcept
{
   #if defined (_MSC_VER)
    _aligned_free (p);
   #else
    std::free (p);
   #endif
}

void* operator new (std::size_t s)                                  { return countedAlloc (s); }
void* operator new[] (std::size_t s)                                { return countedAlloc (s); }
void* operator new (std::size_t s, const std::nothrow_t&) noexcept  { try { return countedAlloc (s); } catch (...) { return nullptr; } }
void* operator new[] (std::size_t s, const std::nothrow_t&) noexcept { try { return countedAlloc (s); } catch (...) { return nullptr; } }
void* operator new (std::size_t s, std::align_val_t a)              { return countedAlignedAlloc (s, a); }
void* operator new[] (std::size_t s, std::align_val_t a)            { return countedAlignedAlloc (s, a); }
void operator delete (void* p) noexcept                             { std::free (p); }
void operator delete[] (void* p) noexcept                           { std::free (p); }
void operator delete (void* p, std::size_t) noexcept                { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept              { std::free (p); }
void operator delete (void* p, std::align_val_t) noexcept           { alignedFree (p); }
void operator delete[] (void* p, std::align_val_t) noexcept         { alignedFree (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept   { alignedFree (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { alignedFree (p); }

//==================================================================================================
using namespace anode::dsp;
using namespace anode::test;

static int gChecks = 0, gFailures = 0;

#define CHECK(cond, ...)                                                       \
    do {                                                                       \
        ++gChecks;                                                             \
        if (! (cond)) {                                                        \
            ++gFailures;                                                       \
            std::printf ("    FAIL %s:%d  %s  ", __FILE__, __LINE__, #cond);   \
            std::printf (__VA_ARGS__);                                         \
            std::printf ("\n");                                                \
        }                                                                      \
    } while (0)

static void section (const char* name) { std::printf ("\n[%s]\n", name); }

//==================================================================================================
// Spectral helpers

static std::vector<double> powerSpectrum (const std::vector<float>& x)
{
    const int n = static_cast<int> (x.size());
    std::vector<double> re (static_cast<size_t> (n)), im (static_cast<size_t> (n), 0.0);

    for (int i = 0; i < n; ++i) // 4-term Blackman-Harris, sidelobes -92 dB
    {
        const double t = kTwoPi * i / (n - 1);
        const double w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t);
        re[static_cast<size_t> (i)] = x[static_cast<size_t> (i)] * w;
    }

    fftInPlace (re.data(), im.data(), n, false);
    std::vector<double> p (static_cast<size_t> (n / 2));
    for (int k = 0; k < n / 2; ++k)
        p[static_cast<size_t> (k)] = re[static_cast<size_t> (k)] * re[static_cast<size_t> (k)] + im[static_cast<size_t> (k)] * im[static_cast<size_t> (k)];
    return p;
}

struct AliasResult { double aliasDb, worstSpurDb; };

/** Energy of everything that is not a harmonic of f0, between 20 Hz and `bandTop`, relative to the
    total; plus the strongest single non-harmonic bin relative to the strongest bin. */
static AliasResult measureAliasing (const std::vector<float>& x, double sr, double f0, double bandTop)
{
    const auto p = powerSpectrum (x);
    const int n = static_cast<int> (x.size());
    const double binHz = sr / n;
    std::vector<char> harmonic (p.size(), 0);
    constexpr int guard = 8; // main lobe of the BH4 window is +-4 bins

    for (int h = 1; h * f0 < sr * 0.5; ++h)
    {
        const int centre = static_cast<int> (std::lround (h * f0 / binHz));
        for (int k = std::max (0, centre - guard); k <= std::min (static_cast<int> (p.size()) - 1, centre + guard); ++k)
            harmonic[static_cast<size_t> (k)] = 1;
    }

    double total = 0.0, alias = 0.0, peak = 0.0, spur = 0.0;
    for (size_t k = 1; k < p.size(); ++k)
    {
        total += p[k];
        peak = std::max (peak, p[k]);
        const double f = k * binHz;
        if (! harmonic[k] && f >= 20.0 && f <= bandTop)
        {
            alias += p[k];
            spur = std::max (spur, p[k]);
        }
    }

    return { 10.0 * std::log10 (std::max (alias, 1e-30) / total), 10.0 * std::log10 (std::max (spur, 1e-30) / peak) };
}

static std::vector<float> renderOsc (const Wavetable& wt, double sr, double hz, float frame, double limitNorm, int samples,
                                     int warpMode = 0, float warpAmount = 0.0f)
{
    WavetableOsc osc;
    Rng rng;
    osc.start (rng, false);
    std::vector<float> L (static_cast<size_t> (samples), 0.0f), R (static_cast<size_t> (samples), 0.0f);
    float ones[16];
    std::fill (ones, ones + 16, 1.0f);

    OscRenderParams p;
    p.table = &wt;
    p.frame = frame;
    p.incStart = p.incEnd = hz / sr;
    p.limitNorm = limitNorm;
    p.gain = ones;
    p.warpMode = warpMode;
    p.warpAmount = warpAmount;

    // warm-up so that the analysed segment starts mid-cycle without a transient
    std::vector<float> dummyL (16), dummyR (16);
    for (int i = 0; i < 256; ++i)
        osc.render (p, dummyL.data(), dummyR.data(), 16);

    for (int i = 0; i < samples; i += 16)
        osc.render (p, L.data() + i, R.data() + i, std::min (16, samples - i));
    return L;
}

//==================================================================================================
static void testMipmapBandLimit()
{
    section ("Wavetable: every mip level is band-limited to its harmonic budget");
    Wavetable wt;
    WavetableBuilder::builtin (wt, 0);

    for (int level = 0; level < Wavetable::kNumLevels; ++level)
    {
        const int n = wt.sizeAt (level);
        const int budget = Wavetable::harmonicsAt (level);
        double worst = 0.0;

        for (int frame : { 0, 21, 42, 63 })
        {
            std::vector<double> re (wt.frameData (level, frame), wt.frameData (level, frame) + n), im (static_cast<size_t> (n), 0.0);
            fftInPlace (re.data(), im.data(), n, false);
            double inBand = 0.0, outBand = 0.0;
            for (int k = 1; k < n / 2; ++k)
            {
                const double e = re[static_cast<size_t> (k)] * re[static_cast<size_t> (k)] + im[static_cast<size_t> (k)] * im[static_cast<size_t> (k)];
                (k <= budget ? inBand : outBand) += e;
            }
            worst = std::max (worst, outBand / std::max (inBand, 1e-30));
        }

        const double db = 10.0 * std::log10 (std::max (worst, 1e-30));
        std::printf ("    level %2d: %4d samples, <= %4d harmonics, energy above budget %7.1f dB\n", level, n, budget, db);
        CHECK (db < -100.0, "level %d leaks %.1f dB above its budget", level, db);
    }

    const float* guardRow = wt.frameData (3, 10);
    CHECK (guardRow[wt.sizeAt (3)] == guardRow[0], "guard sample must equal sample 0");
}

static void testAliasing (const std::string& resultsDir)
{
    section ("Oscillator aliasing: saw frame, 48 kHz, 65536-point BH4 FFT, band 20 Hz - 18 kHz");
    constexpr double sr = 48000.0;
    constexpr double band = 18000.0;
    constexpr int samples = 65536;
    Wavetable wt;
    WavetableBuilder::builtin (wt, 0);
    const float sawFrame = 42.0f; // Basic Shapes: frame 42 = pure saw
    const double limit = std::max (0.5 * sr, sr - 18000.0) / sr;

    std::ofstream json (resultsDir + "/aliasing.json");
    json << "{\n  \"sample_rate\": " << sr << ",\n  \"band_top_hz\": " << band << ",\n  \"fft_size\": " << samples
         << ",\n  \"waveform\": \"Basic Shapes frame 42 (saw)\",\n  \"points\": [\n";

    double worstMip = -1000.0;
    bool first = true;

    for (int note = 24; note <= 108; note += 6)
    {
        const double hz = noteToHz (note);
        const auto mip   = measureAliasing (renderOsc (wt, sr, hz, sawFrame, limit, samples), sr, hz, band);
        const auto naive = measureAliasing (renderOsc (wt, sr, hz, sawFrame, 1.0e9, samples), sr, hz, band);
        worstMip = std::max (worstMip, mip.aliasDb);

        std::printf ("    note %3d (%7.1f Hz): mipmapped %7.1f dB (worst spur %7.1f dBc) | level-0 only %7.1f dB (worst spur %7.1f dBc)\n",
                     note, hz, mip.aliasDb, mip.worstSpurDb, naive.aliasDb, naive.worstSpurDb);

        json << (first ? "" : ",\n") << "    {\"note\": " << note << ", \"hz\": " << hz
             << ", \"mip_alias_db\": " << mip.aliasDb << ", \"mip_spur_dbc\": " << mip.worstSpurDb
             << ", \"naive_alias_db\": " << naive.aliasDb << ", \"naive_spur_dbc\": " << naive.worstSpurDb << "}";
        first = false;
    }
    json << "\n  ]\n}\n";

    std::printf ("    worst mipmapped alias energy below 18 kHz: %.1f dB\n", worstMip);
    CHECK (worstMip < -70.0, "mipmapped aliasing %.1f dB exceeds the -70 dB target", worstMip);
}

//==================================================================================================
/** Informational (no pass / fail yet): aliasing of the paths that create new harmonics AFTER the
    band-limited mip read - phase warp, a folded table, and the Thermion saturation stage.
    Every output here is periodic in f0, so the harmonic-mask metric of measureAliasing() applies. */
static std::vector<float> renderThermion (const Wavetable& wt, double sr, double hz, float frame, double limit, int samples,
                                          int os, int filter, float driveDb)
{
    const int warm = 96000;
    auto x = renderOsc (wt, sr, hz, frame, limit, warm + samples);
    for (auto& v : x) v *= 0.5f; // osc peak 1 -> -6 dBFS into the stage, as a voice at default level would be
    std::vector<float> y = x;

    ThermionStage th;
    th.prepare (sr, os, filter);
    th.setParameters (true, driveDb, 0.3f, 0.0f, 1.0f, os, filter);
    th.reset();

    for (int i = 0; i < warm + samples; i += 256)
    {
        const int m = std::min (256, warm + samples - i);
        th.process (x.data() + i, y.data() + i, m); // L = R = the same mono signal
    }
    return std::vector<float> (x.begin() + warm, x.end());
}

static void testNonlinearAliasing (const std::string& resultsDir)
{
    section ("Aliasing after the mip read (informational): warp, folded table, Thermion");
    constexpr double sr = 48000.0, band = 18000.0;
    constexpr int samples = 65536;
    const double limit = std::max (0.5 * sr, sr - 18000.0) / sr;

    Wavetable saw, fold;
    WavetableBuilder::builtin (saw, 0);
    WavetableBuilder::builtin (fold, 6);
    const float sawFrame = 42.0f;

    std::vector<int> notes;
    for (int n = 48; n <= 108; n += 6) notes.push_back (n);

    std::ofstream json (resultsDir + "/aliasing_nonlinear.json");
    json << "{\n  \"sample_rate\": " << sr << ",\n  \"band_top_hz\": " << band << ",\n  \"fft_size\": " << samples
         << ",\n  \"metric\": \"non-harmonic energy 20 Hz - 18 kHz relative to total (dB); worst single non-harmonic bin (dBc)\""
         << ",\n  \"series\": [\n";
    bool firstSeries = true;

    auto series = [&] (const std::string& name, const std::string& group, const std::function<std::vector<float> (double)>& render)
    {
        double worst = -1000.0, worstSpur = -1000.0;
        int worstNote = 0;
        json << (firstSeries ? "" : ",\n") << "    {\"name\": \"" << name << "\", \"group\": \"" << group << "\", \"points\": [";
        firstSeries = false;

        for (size_t i = 0; i < notes.size(); ++i)
        {
            const double hz = noteToHz (notes[i]);
            const auto r = measureAliasing (render (hz), sr, hz, band);
            if (r.aliasDb > worst) { worst = r.aliasDb; worstNote = notes[i]; }
            worstSpur = std::max (worstSpur, r.worstSpurDb);
            json << (i ? ", " : "") << "{\"note\": " << notes[i] << ", \"alias_db\": " << r.aliasDb << ", \"spur_dbc\": " << r.worstSpurDb << "}";
        }
        json << "], \"worst_alias_db\": " << worst << ", \"worst_note\": " << worstNote << ", \"worst_spur_dbc\": " << worstSpur << "}";

        std::printf ("    %-34s worst %7.1f dB at note %3d | worst spur %7.1f dBc | C5 %7.1f  C6 %7.1f  C7 %7.1f\n",
                     name.c_str(), worst, worstNote, worstSpur,
                     measureAliasing (render (noteToHz (72)), sr, noteToHz (72), band).aliasDb,
                     measureAliasing (render (noteToHz (84)), sr, noteToHz (84), band).aliasDb,
                     measureAliasing (render (noteToHz (96)), sr, noteToHz (96), band).aliasDb);
    };

    series ("Saw, no warp (reference)", "reference",
            [&] (double hz) { return renderOsc (saw, sr, hz, sawFrame, limit, samples); });

    for (int mode = 1; mode < static_cast<int> (WarpMode::count); ++mode)
        for (float amt : { 0.5f, 1.0f })
        {
            char name[64];
            std::snprintf (name, sizeof (name), "Saw + Warp %s %d%%", kWarpNames[mode], static_cast<int> (amt * 100));
            series (name, "warp", [&, mode, amt] (double hz) { return renderOsc (saw, sr, hz, sawFrame, limit, samples, mode, amt); });
        }

    for (float frame : { 32.0f, 63.0f })
    {
        char name[64];
        std::snprintf (name, sizeof (name), "Table Sine Fold, frame %d", static_cast<int> (frame));
        series (name, "table", [&, frame] (double hz) { return renderOsc (fold, sr, hz, frame, limit, samples); });
    }

    for (int os : { 0, 1, 2 })
        for (float drive : { 12.0f, 24.0f })
        {
            char name[64];
            std::snprintf (name, sizeof (name), "Saw -> Thermion %s IIR, %d dB", kOversamplingNames[os], static_cast<int> (drive));
            series (name, "thermion", [&, os, drive] (double hz) { return renderThermion (saw, sr, hz, sawFrame, limit, samples, os, 0, drive); });
        }

    for (float drive : { 12.0f, 24.0f })
    {
        char name[64];
        std::snprintf (name, sizeof (name), "Saw -> Thermion 8x FIR, %d dB", static_cast<int> (drive));
        series (name, "thermion", [&, drive] (double hz) { return renderThermion (saw, sr, hz, sawFrame, limit, samples, 2, 1, drive); });
    }

    json << "\n  ]\n}\n";
}

//==================================================================================================
/** Mix = 0.5 sums the latency-aligned dry signal with the wet path, whose IIR half-bands and
    20 kHz pre-filter are not linear-phase. Measures the steady-state gain of the whole stage for
    low-level sines (quasi-linear: drive 0 dB, tape 0, -30 dBFS) at mix 0, 0.5 and 1. */
static void testThermionMixResponse (const std::string& resultsDir)
{
    section ("Thermion Mix = 0.5: dry / wet phase interaction (comb check), 48 kHz, -30 dBFS sines");
    constexpr double sr = 48000.0;
    const std::vector<double> freqs { 100, 1000, 5000, 10000, 14000, 16000, 17000, 18000, 19000, 20000 };
    struct Cfg { int os, filter; const char* name; };
    const Cfg cfgs[] = { { 0, 0, "1x" }, { 1, 0, "4x IIR" }, { 2, 0, "8x IIR" }, { 2, 1, "8x FIR" } };

    auto gainDb = [&] (const Cfg& c, double f, float mix)
    {
        const int len = 24000, skip = 12000;
        std::vector<float> L (static_cast<size_t> (len)), R (static_cast<size_t> (len));
        for (int i = 0; i < len; ++i)
            L[static_cast<size_t> (i)] = R[static_cast<size_t> (i)] = 0.0316f * static_cast<float> (std::sin (kTwoPi * f * i / sr));
        ThermionStage th;
        th.setParameters (true, 0.0f, 0.0f, 0.0f, mix, c.os, c.filter);
        th.prepare (sr, c.os, c.filter);
        for (int i = 0; i < len; i += 256)
            th.process (L.data() + i, R.data() + i, std::min (256, len - i));
        double e = 0.0;
        for (int i = skip; i < len; ++i)
            e += double (L[static_cast<size_t> (i)]) * L[static_cast<size_t> (i)];
        return 10.0 * std::log10 (e / (len - skip) / (0.0316 * 0.0316 * 0.5));
    };

    std::ofstream json (resultsDir + "/thermion_mix_response.json");
    json << "{\n  \"sample_rate\": " << sr << ", \"level_dbfs\": -30, \"drive_db\": 0, \"tape\": 0,\n  \"configs\": [\n";
    double worstDip = 0.0, worstDipBelow16k = 0.0;

    for (size_t ci = 0; ci < std::size (cfgs); ++ci)
    {
        const auto& c = cfgs[ci];
        std::printf ("    %-7s mix 0.5 minus the mean of mix 0 and mix 1 (dB):", c.name);
        json << (ci ? ",\n" : "") << "    {\"name\": \"" << c.name << "\", \"points\": [";
        for (size_t fi = 0; fi < freqs.size(); ++fi)
        {
            const double f = freqs[fi];
            const double g0 = gainDb (c, f, 0.0f), g1 = gainDb (c, f, 1.0f), gh = gainDb (c, f, 0.5f);
            // with matched dry / wet levels a phase-coherent sum stays near the average gain
            const double dip = gh - 0.5 * (g0 + g1);
            worstDip = std::min (worstDip, dip);
            if (f <= 16000.0) worstDipBelow16k = std::min (worstDipBelow16k, dip);
            std::printf (" %g:%+.2f", f / 1000.0, dip);
            json << (fi ? ", " : "") << "{\"hz\": " << f << ", \"dry_db\": " << g0 << ", \"wet_db\": " << g1 << ", \"half_db\": " << gh << ", \"dip_db\": " << dip << "}";
        }
        json << "]}";
        std::printf ("\n");
    }
    json << "\n  ]\n}\n";
    std::printf ("    deepest dip: %.2f dB overall, %.2f dB up to 16 kHz\n", worstDip, worstDipBelow16k);
    CHECK (worstDip > -2.0, "Mix 0.5 comb-filters: deepest dip %.2f dB", worstDip);
}

static void testFilterResponse()
{
    section ("ZDF SVF: magnitude at the cutoff (resonance 0)");
    constexpr double sr = 48000.0;
    const float fc = 1000.0f;
    const float g = VoiceFilter::gFromHz (fc, sr);

    auto gainAt = [&] (int type, double hz)
    {
        VoiceFilter f;
        const int n = 48000;
        std::vector<float> L (static_cast<size_t> (n)), R (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i)
            L[static_cast<size_t> (i)] = R[static_cast<size_t> (i)] = static_cast<float> (std::sin (kTwoPi * hz * i / sr));
        for (int i = 0; i < n; i += 16)
            f.process (L.data() + i, R.data() + i, 16, type, g, g, 0.0f, 0.0f);
        double peak = 0.0;
        for (int i = n / 2; i < n; ++i)
            peak = std::max (peak, static_cast<double> (std::abs (L[static_cast<size_t> (i)])));
        return 20.0 * std::log10 (peak);
    };

    const double lp12 = gainAt (0, fc), lp24 = gainAt (1, fc), hp12 = gainAt (3, fc), bp = gainAt (2, fc);
    const double lp24Decade = gainAt (1, 10.0 * fc);
    std::printf ("    LP12 %.2f dB, LP24 %.2f dB, HP12 %.2f dB, BP %.2f dB at fc; LP24 at 10 fc %.1f dB\n", lp12, lp24, hp12, bp, lp24Decade);
    CHECK (std::abs (lp12 + 3.01) < 0.2, "LP12 at fc: %.2f dB (expected -3.01)", lp12);
    CHECK (std::abs (lp24 + 3.01) < 0.2, "LP24 at fc: %.2f dB (expected -3.01, Butterworth)", lp24);
    CHECK (std::abs (hp12 + 3.01) < 0.2, "HP12 at fc: %.2f dB (expected -3.01)", hp12);
    CHECK (std::abs (bp) < 0.2, "BP at fc: %.2f dB (expected 0)", bp);
    CHECK (lp24Decade < -75.0, "LP24 one decade above fc: %.1f dB (expected about -80)", lp24Decade);
}

static void testZeroAllocation()
{
    section ("Real-time safety: no heap allocation inside process()");
    Rig rig;
    EngineParams p = heavyParams (1, 0);
    rig.prepare (p);

    std::vector<float> L (512), R (512);
    std::vector<MidiEvent> events (64);
    Rng rng;
    rng.seed (99);

    gAllocations = 0;
    gCountAllocations = true;

    for (int block = 0; block < 3000; ++block)
    {
        int count = 0;
        if (block % 7 == 0)  events[static_cast<size_t> (count++)] = noteOn (36 + static_cast<int> (rng.uniform01() * 60), rng.uniform01(), 13);
        if (block % 11 == 0) events[static_cast<size_t> (count++)] = noteOff (36 + static_cast<int> (rng.uniform01() * 60), 200);
        if (block % 50 == 0) events[static_cast<size_t> (count++)] = controller (64, block % 100 == 0 ? 1.0f : 0.0f, 300);
        if (block % 5 == 0)  events[static_cast<size_t> (count++)] = controller (1, rng.uniform01(), 400);

        // parameter changes that touch every code path, including oversampling switches
        p.thOversampling = (block / 400) % 3;
        p.thFilter = (block / 1200) % 2;
        p.filterType = (block / 100) % 4;
        p.osc[0].warpMode = (block / 150) % 5;
        p.thermionOn = (block / 250) % 2 == 0;  // sleeps and wakes the wet path
        p.voiceMode = (block / 600) % 3;        // poly / mono / legato
        p.osc[1].unison = 1 + (block / 90) % 7;
        p.lfo[0].shape = (block / 70) % 6;
        p.cutoffHz = 200.0f + 8000.0f * rng.uniform01();
        rig.engine->setParameters (p);

        Transport t;
        t.playing = true;
        t.ppq = block * 512.0 / 48000.0 * 2.0;
        rig.engine->process (L.data(), R.data(), 512, events.data(), count, t);
    }

    gCountAllocations = false;
    std::printf ("    3000 blocks x 512 samples with notes, CCs and parameter / oversampling changes: %ld allocations\n", gAllocations.load());
    CHECK (gAllocations.load() == 0, "%ld heap allocations on the audio path", gAllocations.load());
}

static void testStabilityFuzz()
{
    section ("Stability: 20 s of randomised parameters, extreme settings, hostile input");
    Rig rig (44100.0, 6, 4);
    EngineParams p = heavyParams (2, 0);
    rig.prepare (p);
    Rng rng;
    rng.seed (2024);
    std::vector<float> L (256), R (256);
    double peak = 0.0;
    long nonFinite = 0;
    std::vector<MidiEvent> events (8);

    for (int block = 0; block < 20 * 44100 / 256; ++block)
    {
        if (block % 20 == 0)
        {
            for (auto& o : p.osc)
            {
                o.position = rng.uniform01(); o.warpMode = static_cast<int> (rng.uniform01() * 5);
                o.warpAmount = rng.uniform01(); o.unison = 1 + static_cast<int> (rng.uniform01() * 7);
                o.detune = rng.uniform01(); o.level = rng.uniform01(); o.octave = static_cast<int> (rng.uniform01() * 7) - 3;
            }
            p.cutoffHz = 20.0f + 20000.0f * rng.uniform01();
            p.resonance = block % 100 == 0 ? 1.0f : rng.uniform01();
            p.filterDrive = rng.uniform01();
            p.filterType = static_cast<int> (rng.uniform01() * 4);
            p.thDriveDb = 36.0f * rng.uniform01();
            p.thTape = rng.uniform01();
            p.thBias = rng.bipolar();
            p.masterDb = 12.0f; // deliberately hot: the limiter must hold the ceiling
            for (auto& s : p.slots)
            {
                s.source = static_cast<int> (rng.uniform01() * srcCount);
                s.dest = static_cast<int> (rng.uniform01() * dstCount);
                s.amount = rng.bipolar();
            }
            if (block % 200 == 0) // hostile host: NaN / Inf parameter values
            {
                p.cutoffHz = std::numeric_limits<float>::quiet_NaN();
                p.osc[0].position = std::numeric_limits<float>::infinity();
            }
        }
        rig.engine->setParameters (p);

        int count = 0;
        if (block % 3 == 0)  events[static_cast<size_t> (count++)] = noteOn (24 + static_cast<int> (rng.uniform01() * 90), rng.uniform01(), 10);
        if (block % 4 == 0)  events[static_cast<size_t> (count++)] = noteOff (24 + static_cast<int> (rng.uniform01() * 90), 100);
        if (block % 9 == 0)
        {
            MidiEvent bend; bend.type = MidiEvent::pitchBend; bend.value = rng.bipolar(); bend.sampleOffset = 50;
            events[static_cast<size_t> (count++)] = bend;
        }

        rig.engine->process (L.data(), R.data(), 256, events.data(), count, {});
        for (int i = 0; i < 256; ++i)
        {
            if (! std::isfinite (L[static_cast<size_t> (i)]) || ! std::isfinite (R[static_cast<size_t> (i)])) ++nonFinite;
            peak = std::max ({ peak, static_cast<double> (std::abs (L[static_cast<size_t> (i)])), static_cast<double> (std::abs (R[static_cast<size_t> (i)])) });
        }
    }

    std::printf ("    non-finite samples: %ld, peak %.5f (ceiling %.5f), internal faults caught: %ld\n",
                 nonFinite, peak, SoftLimiter::kCeiling, rig.engine->getFaultCount());
    CHECK (nonFinite == 0, "%ld non-finite output samples", nonFinite);
    CHECK (peak <= SoftLimiter::kCeiling, "peak %.6f above the -0.3 dBFS ceiling", peak);
}

static void testSilenceAfterRelease()
{
    section ("Tails: voices free themselves and the output decays to silence");
    Rig rig;
    EngineParams p = heavyParams (1, 0);
    p.ampR = 0.2f;
    rig.prepare (p);
    std::vector<float> L (512), R (512);
    std::vector<MidiEvent> on, off;
    for (int n = 48; n < 60; ++n) { on.push_back (noteOn (n)); off.push_back (noteOff (n)); }

    rig.engine->process (L.data(), R.data(), 512, on.data(), static_cast<int> (on.size()), {});
    for (int b = 0; b < 100; ++b) rig.engine->process (L.data(), R.data(), 512, nullptr, 0, {});
    const int held = rig.engine->getActiveVoiceCount();
    rig.engine->process (L.data(), R.data(), 512, off.data(), static_cast<int> (off.size()), {});
    for (int b = 0; b < 5 * 48000 / 512; ++b) rig.engine->process (L.data(), R.data(), 512, nullptr, 0, {});

    double peak = 0.0;
    for (int i = 0; i < 512; ++i) peak = std::max ({ peak, static_cast<double> (std::abs (L[static_cast<size_t> (i)])), static_cast<double> (std::abs (R[static_cast<size_t> (i)])) });
    std::printf ("    12 notes held -> %d voices; 5 s after release: %d voices, peak %.2e\n", held, rig.engine->getActiveVoiceCount(), peak);
    CHECK (held == 12, "expected 12 active voices, got %d", held);
    CHECK (rig.engine->getActiveVoiceCount() == 0, "voices still active after the release");
    CHECK (peak < 1.0e-5, "tail peak %.2e after 5 s", peak);
}

static void testVoiceStealing()
{
    section ("Voice stealing: 3 ms micro-fade instead of a hard cut");
    Rig rig;
    EngineParams p = dryParams();
    p.osc[0].position = 0.0f; // sine
    p.voices = 1;
    rig.prepare (p);

    const int n = 48000;
    std::vector<float> L (static_cast<size_t> (n)), R (static_cast<size_t> (n));
    std::vector<MidiEvent> ev = { noteOn (69, 1.0f, 0), noteOn (76, 1.0f, 24011) }; // steal mid-cycle
    rig.engine->process (L.data(), R.data(), n, ev.data(), 2, {});

    double steadyJump = 0.0, stealJump = 0.0;
    for (int i = 4000; i < 24000; ++i) steadyJump = std::max (steadyJump, static_cast<double> (std::abs (L[static_cast<size_t> (i)] - L[static_cast<size_t> (i - 1)])));
    for (int i = 24000; i < 26000; ++i) stealJump = std::max (stealJump, static_cast<double> (std::abs (L[static_cast<size_t> (i)] - L[static_cast<size_t> (i - 1)])));
    std::printf ("    largest sample step: steady A4 sine %.4f, around the steal %.4f\n", steadyJump, stealJump);
    CHECK (stealJump < 2.0 * steadyJump, "steal step %.4f vs steady %.4f: audible click", stealJump, steadyJump);

    // polyphony limit
    p.voices = 12;
    rig.engine->setParameters (p);
    std::vector<MidiEvent> many;
    for (int k = 0; k < 20; ++k) many.push_back (noteOn (40 + k, 1.0f, k));
    rig.engine->process (L.data(), R.data(), 1024, many.data(), static_cast<int> (many.size()), {});
    std::printf ("    20 simultaneous notes -> %d active voices\n", rig.engine->getActiveVoiceCount());
    CHECK (rig.engine->getActiveVoiceCount() == 12, "expected 12 active voices");
}

static void testSustainPedal()
{
    section ("MIDI: sustain pedal (CC64) holds released notes");
    Rig rig;
    EngineParams p = dryParams();
    p.ampR = 0.05f;
    rig.prepare (p);
    std::vector<float> L (4800), R (4800);

    std::vector<MidiEvent> a = { controller (64, 1.0f), noteOn (60), noteOff (60, 100) };
    rig.engine->process (L.data(), R.data(), 4800, a.data(), 3, {});
    for (int b = 0; b < 10; ++b) rig.engine->process (L.data(), R.data(), 4800, nullptr, 0, {});
    const int whileHeld = rig.engine->getActiveVoiceCount();

    std::vector<MidiEvent> up = { controller (64, 0.0f) };
    rig.engine->process (L.data(), R.data(), 4800, up.data(), 1, {});
    for (int b = 0; b < 10; ++b) rig.engine->process (L.data(), R.data(), 4800, nullptr, 0, {});
    std::printf ("    1 s after note-off with pedal down: %d voice(s); after pedal up: %d\n", whileHeld, rig.engine->getActiveVoiceCount());
    CHECK (whileHeld == 1, "pedal did not hold the note");
    CHECK (rig.engine->getActiveVoiceCount() == 0, "note not released on pedal up");
}

static void testOversamplingSwitch()
{
    section ("Thermion: oversampling changes fade out / in (5 ms) and update the latency");
    Rig rig;
    EngineParams p = dryParams();
    p.osc[0].position = 0.0f;
    p.thermionOn = true; p.thMix = 1.0f; p.thDriveDb = 6.0f; p.thOversampling = 0;
    rig.prepare (p);
    const int latency1x = rig.engine->getLatencySamples();

    std::vector<float> L (512), R (512), all;
    std::vector<MidiEvent> ev = { noteOn (57) };
    rig.engine->process (L.data(), R.data(), 512, ev.data(), 1, {});
    for (int b = 0; b < 40; ++b) { rig.engine->process (L.data(), R.data(), 512, nullptr, 0, {}); }

    p.thOversampling = 2; p.thFilter = 1; // 1x -> 8x linear phase
    rig.engine->setParameters (p);
    for (int b = 0; b < 40; ++b)
    {
        rig.engine->process (L.data(), R.data(), 512, nullptr, 0, {});
        all.insert (all.end(), L.begin(), L.end());
    }

    double maxStep = 0.0, minRms = 1.0;
    for (size_t i = 1; i < all.size(); ++i) maxStep = std::max (maxStep, static_cast<double> (std::abs (all[i] - all[i - 1])));
    for (size_t i = 0; i + 48 <= all.size(); i += 48)
    {
        double s = 0.0;
        for (size_t k = i; k < i + 48; ++k) s += all[k] * all[k];
        minRms = std::min (minRms, std::sqrt (s / 48.0));
    }

    const int latency8x = rig.engine->getLatencySamples();
    std::printf ("    latency 1x: %d samples, 8x FIR: %d samples; largest step %.4f, quietest 1 ms window %.4f (fade dip)\n",
                 latency1x, latency8x, maxStep, minRms);
    CHECK (latency1x == 0, "1x should have no latency");
    CHECK (latency8x == ThermionStage::latencyFor (2, 1), "reported latency %d != expected %d", latency8x, ThermionStage::latencyFor (2, 1));
    CHECK (maxStep < 0.1, "step %.4f: click during the oversampling switch", maxStep);
    CHECK (minRms < 0.01, "no fade dip found: the switch was not crossfaded");
}

static void testDeterminism()
{
    section ("Determinism: identical input -> bit-identical output");
    auto run = []
    {
        Rig rig;
        rig.prepare (heavyParams (1, 0));
        std::vector<float> L (512), R (512), out;
        std::vector<MidiEvent> ev = { noteOn (48), noteOn (55), noteOn (60) };
        rig.engine->process (L.data(), R.data(), 512, ev.data(), 3, {});
        out.insert (out.end(), L.begin(), L.end());
        for (int b = 0; b < 50; ++b)
        {
            rig.engine->process (L.data(), R.data(), 512, nullptr, 0, {});
            out.insert (out.end(), L.begin(), L.end());
        }
        return out;
    };
    const auto a = run(), b = run();
    CHECK (a == b, "two runs differ");
}

static void testWavFrameImport()
{
    section ("Wavetable import path: 3 user frames spread over 64, peak-normalised");
    std::vector<float> frames (3 * 2048);
    for (int i = 0; i < 2048; ++i)
    {
        const double x = i / 2048.0;
        frames[static_cast<size_t> (i)]        = static_cast<float> (0.3 * std::sin (kTwoPi * x));
        frames[static_cast<size_t> (2048 + i)] = static_cast<float> (0.3 * std::sin (kTwoPi * 3 * x));
        frames[static_cast<size_t> (4096 + i)] = static_cast<float> (0.3 * std::sin (kTwoPi * 9 * x));
    }
    Wavetable wt;
    WavetableBuilder::fromFrames (wt, frames, 2048, 3);

    float peakFirst = 0.0f, peakLast = 0.0f;
    for (int i = 0; i < 2048; ++i)
    {
        peakFirst = std::max (peakFirst, std::abs (wt.frameData (0, 0)[i]));
        peakLast = std::max (peakLast, std::abs (wt.frameData (0, 63)[i]));
    }
    std::printf ("    peak of frame 0: %.4f, frame 63: %.4f\n", peakFirst, peakLast);
    CHECK (std::abs (peakFirst - 1.0f) < 1e-3f && std::abs (peakLast - 1.0f) < 1e-3f, "frames not normalised");

    const double ninth = wt.read (0, 63.0f, 1.0 / 36.0); // sin(2 pi 9 / 36) = 1
    CHECK (std::abs (ninth - 1.0) < 1e-2, "last frame should be the 9th harmonic (got %.4f)", ninth);
}

//==================================================================================================
static double maxStep (const std::vector<float>& x, int from, int to)
{
    double m = 0.0;
    for (int i = std::max (1, from); i < std::min (to, static_cast<int> (x.size())); ++i)
        m = std::max (m, static_cast<double> (std::abs (x[static_cast<size_t> (i)] - x[static_cast<size_t> (i - 1)])));
    return m;
}

static double rms (const std::vector<float>& x, int from, int to)
{
    double e = 0.0;
    for (int i = from; i < to; ++i)
        e += double (x[static_cast<size_t> (i)]) * x[static_cast<size_t> (i)];
    return std::sqrt (e / std::max (1, to - from));
}

/** Renders `blocks` blocks of 256 samples, calling `change (block)` before each one. */
template <typename Change>
static std::vector<float> renderBlocks (Rig& rig, EngineParams& p, int blocks, Change&& change, std::vector<MidiEvent> firstEvents = {})
{
    std::vector<float> out;
    std::vector<float> L (256), R (256);
    for (int b = 0; b < blocks; ++b)
    {
        if (change (b))
            rig.engine->setParameters (p);
        const auto* ev = b == 0 ? firstEvents.data() : nullptr;
        rig.engine->process (L.data(), R.data(), 256, ev, b == 0 ? static_cast<int> (firstEvents.size()) : 0, {});
        out.insert (out.end(), L.begin(), L.end());
    }
    return out;
}

static void testWarpSwitch()
{
    section ("Warp: 4x oscillator path is crossfaded on mode changes (no click)");
    Rig rig;
    EngineParams p = dryParams();
    p.osc[0].position = 0.0f; // sine: any discontinuity would stand out
    p.osc[0].warpAmount = 0.6f;
    rig.prepare (p);

    // 0.0 - 0.5 s Off, 0.5 - 1.0 s Bend, then Sync, Off again; switch points mid-block
    const auto out = renderBlocks (rig, p, 375, [&] (int b)
    {
        const int mode = b < 94 ? 0 : b < 188 ? 1 : b < 282 ? 2 : 0;
        if (mode == p.osc[0].warpMode) return false;
        p.osc[0].warpMode = mode;
        return true;
    }, { noteOn (81, 1.0f, 0) }); // A5, 880 Hz

    const int sw[3] = { 94 * 256, 188 * 256, 282 * 256 };
    double steady = 0.0, around = 0.0;
    steady = std::max ({ maxStep (out, 4000, sw[0] - 300), maxStep (out, sw[0] + 300, sw[1] - 300),
                         maxStep (out, sw[1] + 300, sw[2] - 300), maxStep (out, sw[2] + 300, static_cast<int> (out.size())) });
    for (int s : sw)
        around = std::max (around, maxStep (out, s - 64, s + 300));
    std::printf ("    largest sample step: steady (all four modes) %.4f, at the three switches %.4f\n", steady, around);
    CHECK (around < 1.25 * steady, "switch step %.4f vs steady %.4f: click on warp mode change", around, steady);
}

static void testThermionSleep()
{
    section ("Thermion off / Mix 0: wet path sleeps, latency stays, wake-up is click-free");
    Rig rig;
    EngineParams p = dryParams();
    p.osc[0].position = 0.0f;
    p.osc[0].level = 0.5f;
    p.thermionOn = true; p.thOversampling = 1; p.thDriveDb = 18.0f;
    rig.prepare (p);

    bool slept = false;
    int latencyMin = 1 << 30, latencyMax = -1;
    const auto out = renderBlocks (rig, p, 563, [&] (int b) // 3 s
    {
        latencyMin = std::min (latencyMin, rig.engine->getLatencySamples());
        latencyMax = std::max (latencyMax, rig.engine->getLatencySamples());
        if (b == 150) { p.thermionOn = false; return true; }  // 0.8 s
        if (b == 300) { slept = ! rig.engine->isThermionWetActive(); return false; }
        if (b == 375) { p.thermionOn = true; return true; }   // 2.0 s
        return false;
    }, { noteOn (57, 1.0f, 0) });

    const double steady = std::max (maxStep (out, 8000, 150 * 256), maxStep (out, 260 * 256, 375 * 256));
    const double offRamp = maxStep (out, 150 * 256, 260 * 256);
    const double wake = maxStep (out, 375 * 256, 470 * 256);
    const double rmsOn = rms (out, 100 * 256, 150 * 256), rmsBack = rms (out, 500 * 256, 560 * 256);
    std::printf ("    asleep after switching off: %s | latency %d ... %d samples\n", slept ? "yes" : "NO", latencyMin, latencyMax);
    std::printf ("    largest step: steady %.4f, switching off %.4f, waking up %.4f | RMS before %.4f, after wake %.4f\n",
                 steady, offRamp, wake, rmsOn, rmsBack);
    CHECK (slept, "wet path still running with Thermion off");
    CHECK (latencyMin == latencyMax, "latency changed (%d ... %d)", latencyMin, latencyMax);
    CHECK (wake < 1.25 * steady && offRamp < 1.25 * steady, "click when Thermion sleeps / wakes (%.4f / %.4f vs %.4f)", offRamp, wake, steady);
    CHECK (std::abs (20.0 * std::log10 (rmsBack / rmsOn)) < 0.5, "level after wake-up differs: %.4f vs %.4f", rmsBack, rmsOn);
}

static void testMonoLegato()
{
    section ("Voice modes: Mono retriggers, Legato glides without retrigger, key stack");
    auto run = [] (int mode, double& rmsAfter, double& stepAfter, double& steady, int& voicesAfter, int& noteAfterRelease, int& noteEnd)
    {
        Rig rig;
        EngineParams p = dryParams();
        p.osc[0].position = 0.0f;
        p.voiceMode = mode; p.glide = 0.05f;
        p.ampA = 0.01f; p.ampD = 0.15f; p.ampS = 0.4f; p.ampR = 0.1f;
        rig.prepare (p);

        std::vector<float> L (256), R (256), out;
        auto block = [&] (std::vector<MidiEvent> ev)
        {
            rig.engine->process (L.data(), R.data(), 256, ev.data(), static_cast<int> (ev.size()), {});
            out.insert (out.end(), L.begin(), L.end());
        };
        block ({ noteOn (60, 1.0f, 0) });
        for (int b = 1; b < 94; ++b) block ({});            // 0.5 s: settled at sustain
        block ({ noteOn (67, 1.0f, 100) });                   // overlapping key
        voicesAfter = rig.engine->getActiveVoiceCount();
        for (int b = 0; b < 40; ++b) block ({});
        block ({ noteOff (67, 0) });                          // back to the held C4
        noteAfterRelease = rig.engine->getSoundingNote();
        for (int b = 0; b < 20; ++b) block ({});
        block ({ noteOff (60, 0) });
        for (int b = 0; b < 60; ++b) block ({});
        noteEnd = rig.engine->getActiveVoiceCount();

        // A sine of amplitude a at f Hz has a largest sample step of a * 2 pi f / fs. Steps are
        // normalised by that bound, using the local peak and the higher of the two pitches, so the
        // ratio stays ~1 for a smooth transition and only a discontinuity pushes it up.
        const int t = 94 * 256 + 100;
        auto normalisedStep = [&] (int from, int to)
        {
            double worst = 0.0;
            for (int i = from; i < to; ++i)
            {
                double peak = 1.0e-9;
                for (int j = i - 96; j <= i + 96; ++j)
                    peak = std::max (peak, static_cast<double> (std::abs (out[static_cast<size_t> (j)])));
                const double bound = peak * kTwoPi * noteToHz (67) / 48000.0;
                worst = std::max (worst, std::abs (out[static_cast<size_t> (i)] - out[static_cast<size_t> (i - 1)]) / bound);
            }
            return worst;
        };
        steady = normalisedStep (60 * 256, t - 200);
        stepAfter = normalisedStep (t - 32, t + 2400);
        rmsAfter = rms (out, t + 240, t + 960) / rms (out, 70 * 256, t); // 5 - 20 ms after (attack peak) vs before
    };

    double rL, sL, stL, rM, sM, stM; int vL, nL, eL, vM, nM, eM;
    run (2, rL, sL, stL, vL, nL, eL);
    run (1, rM, sM, stM, vM, nM, eM);
    std::printf ("    (step = largest |y[n]-y[n-1]| / (local peak x 2 pi f_G4 / fs); a smooth sine stays <= 1)\n");
    std::printf ("    Legato: level 5-20 ms after the 2nd key %.2fx, step %.3f (steady %.3f), voices %d, after key-up plays %d\n", rL, sL, stL, vL, nL);
    std::printf ("    Mono:   level 5-20 ms after the 2nd key %.2fx, step %.3f (steady %.3f), voices %d, after key-up plays %d\n", rM, sM, stM, vM, nM);
    CHECK (vL == 1 && vM == 1, "mono modes must use one voice (legato %d, mono %d)", vL, vM);
    CHECK (std::abs (rL - 1.0) < 0.1, "legato retriggered the envelope (level x%.2f)", rL);
    CHECK (rM > 1.5, "mono did not retrigger the envelope (level x%.2f)", rM);
    CHECK (sL < 1.1 && sM < 1.1, "click on the note change (normalised step legato %.3f / mono %.3f)", sL, sM);
    CHECK (nL == 60 && nM == 60, "releasing the top key should return to the held key (legato %d, mono %d)", nL, nM);
    CHECK (eL == 0 && eM == 0, "voice still active after all keys are up");
}

/** Every transition the engine is expected to make without a click. For each one the largest
    sample step around the transition is compared with the largest step of the same patch in its
    steady states before and after (ratio ~1 = no discontinuity). Results: click_tests.json. */
static void testTransitions (const std::string& resultsDir)
{
    section ("Transitions: largest sample step around each change vs the steady signal");
    std::ofstream json (resultsDir + "/click_tests.json");
    json << "{\n  \"metric\": \"max |y[n]-y[n-1]| within the transition window / max of the steady windows before and after\",\n  \"tests\": [\n";
    bool first = true;

    struct Change { int block; std::function<void (EngineParams&)> apply; };
    auto run = [&] (const char* name, EngineParams p, std::vector<MidiEvent> notes, std::vector<Change> changes,
                    int blocks, int windowBlocks, double limit)
    {
        Rig rig;
        rig.prepare (p);
        size_t next = 0;
        const auto out = renderBlocks (rig, p, blocks, [&] (int b)
        {
            bool changed = false;
            while (next < changes.size() && changes[next].block == b)
            {
                changes[next++].apply (p);
                changed = true;
            }
            return changed;
        }, notes);

        double worstRatio = 0.0, worstStep = 0.0, worstSteady = 0.0;
        for (size_t i = 0; i < changes.size(); ++i)
        {
            const int at = changes[i].block * 256;
            const int prevEnd = at - 256;
            const int nextStart = at + windowBlocks * 256;
            const int prevStart = i == 0 ? std::max (12000, prevEnd - 8000) : std::max (changes[i - 1].block * 256 + windowBlocks * 256, prevEnd - 8000);
            const int nextEnd = std::min (static_cast<int> (out.size()), nextStart + 8000);
            const double steady = std::max (maxStep (out, prevStart, prevEnd), maxStep (out, nextStart, nextEnd));
            const double step = maxStep (out, at - 256, nextStart);
            if (step / steady > worstRatio) { worstRatio = step / steady; worstStep = step; worstSteady = steady; }
        }
        std::printf ("    %-46s worst ratio %.3f (step %.4f, steady %.4f)\n", name, worstRatio, worstStep, worstSteady);
        CHECK (worstRatio < limit, "%s: transition step %.3fx the steady step", name, worstRatio);
        json << (first ? "" : ",\n") << "    {\"name\": \"" << name << "\", \"changes\": " << changes.size()
             << ", \"worst_ratio\": " << worstRatio << ", \"step\": " << worstStep << ", \"steady\": " << worstSteady << "}";
        first = false;
    };

    EngineParams base = dryParams();
    base.osc[0].level = 0.5f;
    base.thermionOn = true; base.thDriveDb = 12.0f;

    // 16 notes at once in poly mode: 12 sound, 4 steal (3 ms fade each)
    {
        EngineParams p = base;
        p.osc[0].position = 0.0f;
        std::vector<MidiEvent> chord;
        for (int k = 0; k < 12; ++k) chord.push_back (noteOn (48 + 2 * k, 0.8f, 0));
        std::vector<Change> ch;
        // the 4 extra notes arrive one per change point through a "noteOn" hook below
        Rig rig;
        rig.prepare (p);
        std::vector<float> out, L (256), R (256);
        for (int b = 0; b < 200; ++b)
        {
            std::vector<MidiEvent> ev;
            if (b == 0) ev = chord;
            if (b == 100) for (int k = 0; k < 4; ++k) ev.push_back (noteOn (80 + k, 0.8f, 37 + 41 * k));
            rig.engine->process (L.data(), R.data(), 256, ev.data(), static_cast<int> (ev.size()), {});
            out.insert (out.end(), L.begin(), L.end());
        }
        const double steady = std::max (maxStep (out, 60 * 256, 99 * 256), maxStep (out, 104 * 256, 140 * 256));
        const double step = maxStep (out, 99 * 256, 104 * 256);
        std::printf ("    %-46s worst ratio %.3f (step %.4f, steady %.4f), voices %d\n", "16 notes (12 + 4 stolen), sines",
                     step / steady, step, steady, rig.engine->getActiveVoiceCount());
        CHECK (step / steady < 1.25, "voice stealing click: %.3fx", step / steady);
        json << (first ? "" : ",\n") << "    {\"name\": \"16 notes (12 + 4 stolen), sines\", \"changes\": 4, \"worst_ratio\": " << step / steady
             << ", \"step\": " << step << ", \"steady\": " << steady << "}";
        first = false;
    }

    // A low sine has a small steady step, so any discontinuity in the switched paths stands out
    // (a bright saw would hide steps up to its own edge height of ~0.37).
    EngineParams saw = base;
    saw.osc[0].position = 0.0f;
    const std::vector<MidiEvent> a5 { noteOn (57, 1.0f, 0) }; // A3, 220 Hz

    run ("Oversampling 1x -> 4x -> 8x -> 1x (IIR)", [&] { auto p = saw; p.thOversampling = 0; return p; }(), a5,
         { { 60,  [] (EngineParams& p) { p.thOversampling = 1; } },
           { 120, [] (EngineParams& p) { p.thOversampling = 2; } },
           { 180, [] (EngineParams& p) { p.thOversampling = 0; } } }, 240, 6, 1.25);

    run ("Filter IIR <-> FIR at 4x and 8x", [&] { auto p = saw; p.thOversampling = 1; return p; }(), a5,
         { { 60,  [] (EngineParams& p) { p.thFilter = 1; } },
           { 120, [] (EngineParams& p) { p.thOversampling = 2; } },
           { 180, [] (EngineParams& p) { p.thFilter = 0; } } }, 240, 6, 1.25);

    for (int os : { 1, 2 })
        for (int filter : { 0, 1 })
        {
            char name[80];
            std::snprintf (name, sizeof (name), "Mix 0 -> 0.5 -> 0 -> 1 (%s %s, sleep / wake)", kOversamplingNames[os], filter ? "FIR" : "IIR");
            run (name, [&] { auto p = saw; p.thOversampling = os; p.thFilter = filter; p.thMix = 0.0f; return p; }(), a5,
                 { { 60,  [] (EngineParams& p) { p.thMix = 0.5f; } },
                   { 140, [] (EngineParams& p) { p.thMix = 0.0f; } },
                   { 220, [] (EngineParams& p) { p.thMix = 1.0f; } } }, 300, 24, 1.25);
        }

    run ("Thermion on / off / on (4x IIR, Mix 0.7)", [&] { auto p = saw; p.thOversampling = 1; p.thMix = 0.7f; return p; }(), a5,
         { { 60,  [] (EngineParams& p) { p.thermionOn = false; } },
           { 160, [] (EngineParams& p) { p.thermionOn = true; } } }, 260, 24, 1.25);

    json << "\n  ]\n}\n";
}

static void testTableCache (const std::string& resultsDir)
{
    section ("Wavetable switching: v1 rebuilt on every change, v1.1 reads a prebuilt cache");
    using Clock = std::chrono::steady_clock;
    auto ms = [] (Clock::duration d) { return std::chrono::duration<double, std::milli> (d).count(); };

    std::vector<double> buildMs;
    std::size_t bytes = 0;
    for (int i = 0; i < WavetableBuilder::kNumBuiltins; ++i)
    {
        Wavetable wt;
        const auto t0 = Clock::now();
        WavetableBuilder::builtin (wt, i);
        buildMs.push_back (ms (Clock::now() - t0));
        bytes += wt.bytes();
    }

    const auto c0 = Clock::now();
    auto cache = std::make_unique<WavetableCache>();
    while (! cache->allReady())
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
    const double cacheWallMs = ms (Clock::now() - c0);

    constexpr int lookups = 1000000;
    const Wavetable* sink = nullptr;
    const auto l0 = Clock::now();
    for (int i = 0; i < lookups; ++i)
        sink = cache->tryGet (i & 7);
    const double lookupNs = ms (Clock::now() - l0) * 1.0e6 / lookups;

    // the cached tables are the same tables
    bool identical = sink != nullptr;
    for (int i = 0; i < WavetableBuilder::kNumBuiltins && identical; ++i)
    {
        Wavetable fresh;
        WavetableBuilder::builtin (fresh, i);
        const Wavetable* c = cache->tryGet (i);
        for (int l = 0; l < Wavetable::kNumLevels && identical; ++l)
            for (int f = 0; f < Wavetable::kFrames && identical; ++f)
                identical = std::memcmp (fresh.frameData (l, f), c->frameData (l, f), sizeof (float) * static_cast<size_t> (fresh.sizeAt (l))) == 0;
    }

    double worst = 0.0, sum = 0.0;
    for (double b : buildMs) { worst = std::max (worst, b); sum += b; }
    std::printf ("    v1   per switch (build on the message thread): mean %.1f ms, worst %.1f ms (", sum / buildMs.size(), worst);
    for (size_t i = 0; i < buildMs.size(); ++i) std::printf ("%s%.0f", i ? " " : "", buildMs[i]);
    std::printf (")\n    v1.1 per switch (audio thread, atomic load): %.1f ns | background build of all 8 at start-up: %.0f ms\n", lookupNs, cacheWallMs);
    std::printf ("    memory: %.2f MB per table, %.1f MB for all 8 (one copy per process) | cache == fresh build: %s\n",
                 bytes / 8.0 / 1048576.0, bytes / 1048576.0, identical ? "yes" : "NO");
    CHECK (identical, "cached table differs from a fresh build");

    std::ofstream json (resultsDir + "/table_switch.json");
    json << "{\n  \"cpu\": \"" << cpuName() << "\",\n  \"v1_build_ms\": [";
    for (size_t i = 0; i < buildMs.size(); ++i) json << (i ? ", " : "") << buildMs[i];
    json << "],\n  \"v11_lookup_ns\": " << lookupNs << ",\n  \"v11_startup_build_all_ms\": " << cacheWallMs
         << ",\n  \"bytes_per_table\": " << bytes / 8 << ",\n  \"bytes_all\": " << bytes << "\n}\n";
}

//==================================================================================================
int main (int argc, char** argv)
{
    const std::string resultsDir = argc > 1 ? argv[1] : ".";
    std::printf ("Anode DSP tests (%s)\n", cpuName().c_str());

    testMipmapBandLimit();
    testAliasing (resultsDir);
    testNonlinearAliasing (resultsDir);
    testThermionMixResponse (resultsDir);
    testFilterResponse();
    testZeroAllocation();
    testStabilityFuzz();
    testSilenceAfterRelease();
    testVoiceStealing();
    testSustainPedal();
    testOversamplingSwitch();
    testDeterminism();
    testWavFrameImport();
    testWarpSwitch();
    testThermionSleep();
    testMonoLegato();
    testTableCache (resultsDir);
    testTransitions (resultsDir);

    std::printf ("\n%d checks, %d failed\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
