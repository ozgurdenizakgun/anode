# ANODE

[![build-macos](https://github.com/ozgurdenizakgun/anode/actions/workflows/build-macos.yml/badge.svg)](https://github.com/ozgurdenizakgun/anode/actions/workflows/build-macos.yml)
[![build-windows](https://github.com/ozgurdenizakgun/anode/actions/workflows/build-windows.yml/badge.svg)](https://github.com/ozgurdenizakgun/anode/actions/workflows/build-windows.yml)
[![test-web](https://github.com/ozgurdenizakgun/anode/actions/workflows/test-web.yml/badge.svg)](https://github.com/ozgurdenizakgun/anode/actions/workflows/test-web.yml)
[![release](https://img.shields.io/github/v/release/ozgurdenizakgun/anode?color=FF7A2F)](https://github.com/ozgurdenizakgun/anode/releases/latest)
[![licence](https://img.shields.io/badge/licence-AGPLv3-38BDF8)](LICENSE)

A hybrid wavetable synth with a tube and tape stage. Two morphing oscillators, a zero-delay filter and
visible modulation feed **Thermion**: a 12AX7 triode solved in the time domain, followed by
Jiles-Atherton tape hysteresis. 118 presets, 61 of them live instruments from grand piano to bağlama,
modelled without samples. Free, for macOS, Windows and the browser.

**[Play it in the browser](https://ozgurdenizakgun.github.io/anode/)** ·
**[Download](https://github.com/ozgurdenizakgun/anode/releases/latest)** ·
[Anode Studio, the groovebox](https://github.com/ozgurdenizakgun/anode-studio)

![Anode](docs/screenshot.png)

*"Wobble Bass 1/8" with four notes held, drawn by `ui_snapshot`. More:
[Init](docs/ui_init.png), [Tube Reese Bass](docs/ui_reese_legato.png).*

*Türkçe: Lamba ve bant katmanı olan bir wavetable synth. macOS ve Windows için eklenti; kurmadan
denemek için [tarayıcı sürümü](https://ozgurdenizakgun.github.io/anode/). Sayfa Türkçe ve İngilizce.*

## Download

| System | File | Contains |
|---|---|---|
| **macOS 11+**, Apple Silicon and Intel | `Anode-v<version>-macOS-universal.pkg` (or `.zip`) | AU, VST3, Standalone |
| **Windows x64** | `Anode-v<version>-Windows-x64.zip` | VST3, Standalone |
| **Any modern browser** | [open the page](https://ozgurdenizakgun.github.io/anode/) | the same engine, nothing to install |

The files are not signed with a paid developer certificate, so macOS and Windows warn the first time:
see [Install](#install).

## In the browser

<img src="docs/web.png" alt="Anode in the browser" width="70%">

The page runs the same `src/dsp/` engine, compiled to WebAssembly: all 118 presets, **every parameter
of the plug-in**, a 3D wavetable view, an oscilloscope and your own `.wav` wavetables. Play it with the
demo loops, the computer keyboard (`A`–`K`, `W` `E` `T` `Y` `U`, octave `Z` / `X`), the on-screen piano
or a MIDI keyboard. It works offline after the first visit and can be installed as an app from the
browser's menu.

Want to build a beat? **[Anode Studio](https://ozgurdenizakgun.github.io/anode-studio/)** puts three of
these engines next to drums, a piano roll and a mixer.

## Listen

These clips are rendered offline by `anode_render_demo` through the real plug-in processor:
48 kHz / 24-bit, not normalised or post-processed.

| Clip | Preset | Waveform + spectrogram |
|---|---|---|
| [anode_grand_piano.wav](docs/demos/anode_grand_piano.wav) | Grand Piano | [png](docs/demos/anode_grand_piano.png) |
| [anode_solo_violin.wav](docs/demos/anode_solo_violin.wav) | Solo Violin | [png](docs/demos/anode_solo_violin.png) |
| [anode_baglama.wav](docs/demos/anode_baglama.wav) | Baglama | [png](docs/demos/anode_baglama.png) |
| [anode_sub_808.wav](docs/demos/anode_sub_808.wav) | Sub 808 | [png](docs/demos/anode_sub_808.png) |
| [anode_reese_bass.wav](docs/demos/anode_reese_bass.wav) | Tube Reese Bass | [png](docs/demos/anode_reese_bass.png) |
| [anode_vowel_pad.wav](docs/demos/anode_vowel_pad.wav) | Vowel Pad | [png](docs/demos/anode_vowel_pad.png) |
| [anode_sync_lead.wav](docs/demos/anode_sync_lead.wav) | Sync Lead | [png](docs/demos/anode_sync_lead.png) |

## Features

| Section | What it does |
|---|---|
| **Osc A / B** | 64-frame wavetables, octave mipmaps (FFT band-limited), 4-point Hermite lookup, WT position morph, warp (Bend, Sync, Mirror, Asym) with a **4x oversampled path while warp is on**, 1–7 unison with detune and stereo spread, octave / semi / fine, level, pan |
| **Tables** | 8 procedural tables (Basic Shapes, PWM, Saw Sync, Harmonic Sweep, FM Glass, Vowel Formants, Sine Fold, Thermion Tube), built once per process in the background and switched instantly. **Drag-and-drop `.wav` / `.aif`** is imported on a background thread (2048-sample frames, up to 64; a shorter single cycle is resampled). Imported tables are saved inside the project. |
| **Sub / Noise** | Sub −1 / −2 octaves (sine or PolyBLEP square); white / pink noise with a tone filter |
| **Filter** | Zero-delay-feedback SVF: LP12, LP24 (Butterworth-aligned), BP, HP; drive, keytrack, envelope amount |
| **Modulation** | Amp ADSR, Mod ADSR, 2 LFOs (6 shapes, Hz or host-BPM sync with bar-locked phase, retrigger), **6-slot matrix** over 9 sources and 19 destinations; knobs show a **live modulation ring** |
| **Thermion** | Drive (12AX7), Tape (hysteresis), Bias, Mix; 1x / 4x / 8x oversampling with low-latency IIR or linear-phase FIR; latency reported to the host. Phase-matched dry path, so there is no comb filtering at Mix < 1. The stage sleeps at Mix 0 or when off, at constant latency. 5 ms fade on changes; loudness-matched. |
| **Output** | Stereo chorus, M/S width, master, soft limiter with a hard −0.3 dBFS ceiling |
| **Performance** | **Poly / Mono / Legato** voice modes, 12 voices, 3 ms micro-fade voice stealing, glide, **pitch-bend range selector** (±1 … ±24, ±2 default), mod wheel (CC1), sustain (CC64), channel aftertouch |
| **Presets** | Init and 117 factory presets in 13 categories. Synth sounds: **Bass, Lead, Pad, Pluck, Keys, Strings & Brass, FX & Texture** (8 each). Live instruments: **Acoustic Keys, Guitar & Bass, Orchestra, Wind & Brass, Mallets & World, Anatolian** (61), from grand piano and violin to bağlama, ud and ney. These are modelled, not sampled: each brings its own wavetable, computed from the harmonics and body resonances of the instrument, in the User WAV slot. The header menu groups them by category, and < / > step through them in that order. **File** saves and loads your own sounds as `.anodepreset` files. All are level-matched; program changes are declicked. The host's program list stays flat, and the program numbers of v1.1's 17 presets are unchanged. |

UI palette: obsidian `#101216` surfaces, anode orange `#FF7A2F` for the sound path (oscillators,
filter, amp, Thermion), cyan `#38BDF8` for everything that modulates (mod rings, LFOs, mod
envelope, matrix).

## Measured, not claimed

**[RESULTS.md](RESULTS.md)** has every number, the conditions it was measured under, and its
limits. Highlights (Apple M6):

- **Oscillator aliasing, plain (unwarped) saw** at 48 kHz, 20 Hz–18 kHz: worst **−87.1 dB** over
  MIDI 24–108, −92.2 dB over C3–C7.
  - This figure is for the plain saw only.
  - Warped oscillators measure −45.6 … −93.7 dB at 50 % warp (C3–C7).
  - At 100 %, Bend and Asym remain at −25.6 and −41.1 dB.
  - Saw through Thermion 8x measures −75 … −79 dB; Thermion 1x measures −27 … −37 dB.
- **0 heap allocations** on the audio path over 3000 blocks with notes, CCs, and oversampling,
  Thermion and voice-mode switches.
- **CPU**, as % of the real-time budget on one core:
  - Init patch: 6.0 %.
  - Heaviest patch (12 voices × 14 unison lanes, Warp Bend on both oscillators, Thermion 8x):
    34.7 %.
  - The same patch with Warp Off: 16.5 %.
- **Tests:** 56 core DSP checks and 823 plug-in checks, 0 failed, on Apple Silicon; 56 and 822 as Intel
  code under Rosetta 2, also 0 failed. They include projects saved by v1.1.0, v1.2.0 and v1.2.1, which load with
  every parameter and user wavetable intact.
- **Validators:** `auval -strict` and `pluginval` 1.0.4 at strictness 10 pass for AU and VST3 (both
  architectures) and for the Windows VST3. They run on every push; on the hosted Mac without the GUI
  tests, because its virtual GPU driver aborts them (they pass on a real Mac and on Windows).
  Steinberg's own VST3 `validator` has not been run.

## Install

### macOS

1. Double-click `Anode-v<version>-macOS-universal.pkg`. It is not signed, so macOS refuses the first time.
2. Open **System Settings → Privacy & Security**, scroll down, click **Open Anyway** next to the Anode
   message and confirm.
3. Choose **Install for me only** (no password needed). AU and VST3 go to `~/Library/Audio/Plug-Ins`,
   the app to `~/Applications`.
4. Quit and reopen the DAW.

In **GarageBand / Logic** Anode is under *Audio Units → Ozda → Anode* on a software-instrument track;
in **FL Studio** rescan plug-ins and add it as a generator.

If you copy the bundles from the zip by hand instead, clear the download flag once:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Anode.component ~/Library/Audio/Plug-Ins/VST3/Anode.vst3
```

### Windows x64

Copy the **whole `Anode.vst3` folder** to `C:\Program Files\Common Files\VST3\` and rescan plug-ins,
or run `Anode.exe`. SmartScreen may warn about an unknown publisher.

### First steps

- `<` / `>` or the preset name browse the 118 sounds; **File** saves and loads your own.
- Drop a `.wav` on OSC A or OSC B (or press **LOAD**) to use it as a wavetable.
- Drag the bottom-right corner to resize the window (70–200 %).

## Known limitations (v1.4)

**Not tested**
- Loaded in GarageBand, but not worked with at length; not tried by hand in Logic, FL Studio or any
  Windows host.
- A real Intel Mac: the Intel code was tested under Rosetta 2 on Apple Silicon.
- The web page on real phones, in Safari itself, or with MIDI hardware. Automated tests cover Chromium,
  Firefox and WebKit (Safari's engine), and two emulated phones.
- The 40 presets added in v1.2 and the 61 live instruments of v1.4 were set up by parameters and
  level-checked, not auditioned by ear.

**Sound and CPU**
- **Warp Bend and Asym at 100 %** still alias on high notes (−25.6 and −41.1 dB worst over C3–C7), and
  the warp path adds 11 to 14 points of CPU budget on the heaviest patch.
- **Thermion 1x** does no oversampling, so drive aliases (−27 to −37 dB). 4x is the default.
- **Mix 1 in the IIR modes** still runs the phase-matched dry path (0.3–0.6 % CPU).
- **LFO-rate modulation** has no effect while an LFO is host-synced, playing, and retrigger is off.
- **In the browser**, the worst preset averaged 23 % of the block budget (Node 22, Apple Silicon,
  [results](results/wasm_bench.txt)); slower devices may crackle at 8x or with 12 voices.

## Build

Requirements:
- **macOS:** macOS 11+, Xcode command-line tools, CMake ≥ 3.22. Builds are universal (arm64 +
  x86_64); add `-DCMAKE_OSX_ARCHITECTURES=arm64` for a faster build of one architecture.
- **Windows:** Visual Studio with the C++ workload (x64), CMake ≥ 3.22. Configure with
  `cmake -S . -B build -A x64`, then build with
  `cmake --build build --config Release --target Anode_VST3 Anode_Standalone`.

JUCE (`8.0.18-security`, set with `ANODE_JUCE_GIT_TAG`) is shallow-cloned from the official
repository automatically, or point CMake at a local checkout to build offline.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build --config Release -j 10
```

The plug-ins land in `build/Anode_artefacts/Release/`. On macOS each bundle is signed ad-hoc
by a post-build step; Windows builds are not signed.

Optional flags:
- `-DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE` uses a local JUCE.
- `-DANODE_COPY_AFTER_BUILD=ON` copies the AU and VST3 into `~/Library/Audio/Plug-Ins`. The copy
  happens before the bundle is signed, so prefer copying the signed bundles from the artefacts
  folder.

### Browser version (`web/`)

Requires Emscripten 7.0.5 and Node 22. `web/dsp/build.sh` writes `web/public/anode.wasm`; Vite
builds the page into `web/dist/`, with relative paths so it works from any sub-path.

```bash
cd web && npm ci && npm run wasm && npm run build && npx vite preview --base /anode/
```

The page is then at `http://localhost:4173/anode/`. On every push to `main` that touches `web/`,
`src/dsp/` or `src/plugin/Presets.h`, `.github/workflows/deploy-pages.yml` does the same build
with emsdk 7.0.5 and publishes `web/dist/` to GitHub Pages. `npm run bench` reruns the Node
measurement in `results/wasm_bench.txt`; `npm test` runs the browser tests (first
`npx playwright install`).

### Tests, benchmark, demos, plots

The core tests and benchmark need no JUCE:

```bash
cmake -S . -B build-tests -DANODE_BUILD_PLUGIN=OFF && cmake --build build-tests -j 8
```

```bash
./build-tests/dsp_tests results && ./build-tests/bench_cpu results
```

The plug-in-level tests, demo renderer and UI snapshots are built with the plug-in, in `build/`:

```bash
./build/plugin_tests_artefacts/Release/plugin_tests results
```

```bash
./build/anode_render_demo_artefacts/Release/anode_render_demo docs/demos
```

```bash
./build/ui_snapshot_artefacts/Release/AnodeUiSnapshot.app/Contents/MacOS/AnodeUiSnapshot docs/ui_init.png 0
```

Plots (aliasing, CPU, and a waveform + spectrogram per demo clip):

```bash
uv run --with matplotlib --with numpy tests/plot_results.py results docs
```

## Architecture

```text
src/dsp/            JUCE-independent, header-only C++17 core (tests and benchmark build against it alone)
  Wavetable.h       64 x 2048 frames -> 11 FFT-band-limited octave levels, Hermite lookup
  WavetableCache.h  built-in tables: built once per process on a background thread, wait-free lookup
  WavetableOsc.h    phase, WT-position interpolation, warp (4x path + IIR decimation), unison lanes
  NoiseSub.h        sub oscillator, white / pink noise
  ZdfSvf.h          ZDF state-variable filter (LP12/LP24/BP/HP, drive)
  Modulators.h      ADSR, LFO (6 shapes, Hz or BPM sync)
  ModMatrix.h       6-slot router, sources / destinations
  ThermionStage.h   adapter around the vendored Thermion engine (thermion/): smoothing, sleep / wake
  StereoChorus.h    chorus, width, -0.3 dBFS soft limiter
  SynthEngine.h     12-voice engine, poly / mono / legato, voice stealing, MIDI, UI scope tap
src/plugin/         JUCE layer: parameters (APVTS), state, presets, async import, editor and UI
tests/              dsp_tests, bench_cpu, plugin_tests, ui_snapshot, plot_results.py
web/                the browser version (WebAssembly, AudioWorklet, TypeScript) and its tests
tools/              render_demo.cpp (anode_render_demo), make_macos_pkg.sh (the unsigned universal macOS installer)
```

**Real-time rules in `process()`:**
- no locks, no allocation, no file or system calls;
- flush-to-zero on;
- NaN/Inf parameters replaced by defaults, and every output passes the limiter's NaN guard;
- continuous parameters glide over 30 ms.

**Wavetables** reach the audio thread as immutable tables behind an atomic pointer. A replaced
user table is freed on the message thread 2 s later.

**Parameter IDs** are those of v1, plus `voice_mode` appended at the end, so v1 projects load
unchanged; `plugin_tests` checks this with projects saved by the released versions.

## Licence

Anode is free software under the **GNU Affero General Public License v3**; see [LICENSE](LICENSE).

It includes the **Thermion DSP** headers from the author's own `thermion-dsp` project
(`src/dsp/thermion/`, commit `07917cd`, AGPLv3). Seven of those files are unchanged.
`AnalogEngine.h` carries Anode-specific patches. `HalfBandFilters.h` carries one more, a
subnormal flush that is compiled only into the WebAssembly build (`ANODE_FLUSH_DENORMALS`). Both
are marked `ANODE PATCH` and described in [src/dsp/thermion/README.md](src/dsp/thermion/README.md). Anode is built with JUCE 8 under its
AGPLv3 option.

The Thermion triode and tape models are **not calibrated against measurements of a specific
physical device**.
