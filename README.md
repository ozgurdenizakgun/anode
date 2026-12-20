# ANODE
### powered by thermion dsp

Anode is a hybrid wavetable synthesizer for Apple Silicon macOS (AU, VST3, Standalone), with a
Windows x64 build (VST3, Standalone) produced by GitHub Actions. It has:
- two morphing wavetable oscillators with unison;
- a ZDF filter and visible modulation;
- an analog character stage built on **Thermion DSP**: a 12AX7 triode solved in the time domain,
  followed by Jiles-Atherton tape hysteresis.

![Anode](docs/screenshot.png)

*Rendered off-screen by `ui_snapshot` while four notes play "Wobble Bass 1/8".
More: [Init](docs/ui_init.png), [Tube Reese Bass (Legato + glide)](docs/ui_reese_legato.png).*

## Tarayıcıda Dene

**<https://ozgurdenizakgun.github.io/anode/>**: Anode in the browser, nothing to install.

The page runs the same `src/dsp/` engine as the plug-ins, compiled to single-threaded
WebAssembly and played through an AudioWorklet. It has the 57 presets with a category menu,
8 voices (12 optional), Thermion oversampling 1x/4x (8x with a CPU warning), a 3D wavetable view,
an oscilloscope, and `.wav` wavetable import by drag and drop onto Osc A or Osc B. Click
**Ses Motorunu Başlat** first: browsers only start audio after a click.

Four ways to play:
- **Demo loops:** Bass / Reese, Pad and Lead buttons start a sequenced pattern; Durdur stops it.
- **Computer keyboard:** `A`–`K` are the white keys, `W` `E` `T` `Y` `U` the black keys, `Z` / `X`
  change the octave.
- **On-screen piano:** mouse or touch, with glissando; the vertical position sets the velocity.
- **Web MIDI:** "MIDI klavye bağla" connects a MIDI keyboard where the browser supports Web MIDI;
  elsewhere the page shows a short notice instead.

Limits, stated plainly:
- **Tested:** only in a Chromium-based browser on an Apple Silicon Mac. Checked there: loading
  from the `/anode/` sub-path, presets, polyphony, the computer keyboard, the on-screen piano
  (including a 375 px narrow layout) and `.wav` import. The sound itself was not judged by ear in
  the browser.
- **Not tested:** Safari, Firefox, real phones and tablets (touch, iOS audio unlock), and real MIDI
  hardware.
- **CPU:** measured in Node 22 on Apple Silicon, not in a browser. The worst preset averaged
  0.607 ms per 128-sample block (22.8 % of the 2.667 ms budget at 48 kHz); the worst single block
  was 1.583 ms ([results/wasm_bench.txt](results/wasm_bench.txt)). Slower devices may crackle at 8x
  or with 12 voices.
- **Same models, same limits:** the Thermion triode and tape models are not calibrated against
  measurements of a specific physical device. The web page is AGPLv3, like the rest of Anode.

## Anode Studio (browser groovebox)

**<https://ozgurdenizakgun.github.io/anode/studio.html>**: a light, FL Studio-style groovebox
around three Anode engines. Click **Stüdyoyu Başlat**, then **Play**: the last project (or the
first starter beat) plays at once.

- **3 Anode channels** (Bass, Chords, Lead) in **one** WebAssembly module (`web/dsp/studio_wasm.cpp`
  → `studio.wasm`) that shares **one** pool of the 8 built-in wavetables. Every channel has the 57
  presets and every `ParamSpec.h` parameter. Polyphony limits: Bass 2, Chords 6, Lead 4 (changeable).
  Thermion defaults to 4x; presets that ask for 8x are capped at 4x; 8x can be chosen, with a CPU
  warning. A silent channel goes to sleep after ~1 s and costs nothing until its next note.
- **6 procedural drum channels** (Kick, Snare, Clap, Closed Hat, Open Hat, Rim/Perc), synthesised at
  start-up, nothing downloaded: **98 sounds** (16–18 per channel), 3 kit characters (**Trap / 808**,
  **909 Punch**, **Lo-Fi Dusty**), closed hat chokes open hat, Volume / Pan / Pitch / Decay per channel.
- **Timing:** a lookahead scheduler on the AudioContext clock. Drums start with
  `AudioBufferSourceNode.start(when)`; synth notes reach the AudioWorklet stamped with a frame number
  and are applied at that sample inside the block. Swing 50–70 %. Live playback and the `.wav`
  export read the same timeline evaluator (`web/src/studio/timeline.ts`).
- **Channel Rack** (16 or 32 steps, paint by dragging, right-click / Shift for accents),
  **Piano Roll** (C2–C6, move, resize, delete, velocity lane, live playhead), **Synth** panel,
  **Mixer** (9 strips: fader, pan, mute/solo, peak meter, post-fader sends; BPM-synced delay,
  convolution reverb with a procedural impulse, soft limiter), **8 patterns** and a **16-slot song
  chain**, 3 starter projects, Save / Load JSON and `localStorage` autosave.
- **Export WAV** (16-bit with TPDF dither, or 24-bit, 48 kHz stereo): a Worker renders the three Anode
  channels with its own `studio.wasm` faster than real time, then an `OfflineAudioContext` mixes them
  with the drums, sends and limiter through the same mixer graph.
- **Keyboard:** `A`–`K` / `W` `E` `T` `Y` `U` play the selected Anode channel, `Z` / `X` octave,
  `Space` Play / Stop.

Measured in Node 22 on Apple Silicon ([results/studio_wasm_bench.txt](results/studio_wasm_bench.txt)):
`studio.wasm` is 152 kB (66 kB gzip); after the 8 shared tables the heap ends at 40.8 MiB (one
`anode.wasm` alone: 40.4 MiB, so three separate instances would need ~121 MiB); 0 `memory.grow`
events with 120 MiB initial memory. All 57 presets rendered by a Studio channel are bit-identical to
`anode.wasm`. Three channels playing heavy patches (2 + 6 + 4 notes) average 11.8 % of the 2.667 ms
block budget at Thermion 1x, 35.5 % at 4x and 64.8 % at 8x; three sleeping channels ~0 % (13.9 %
if they were rendered).

Limits, stated plainly:
- **Tested:** only in the Chromium-based browser on an Apple Silicon
  Mac, served from an `/anode/` sub-path: start-up, the three starter projects, Play / Stop, Pattern
  and Song mode, the Channel Rack, adding and moving notes in the Piano Roll, the Synth and Mixer
  panels, Save / Load JSON, and Export WAV (pattern 16-bit, song 24-bit: headers, length and level
  checked in code). The worklet load shown in the page there was about 26–43 %.
- **Not tested / not judged:** nothing was listened to by ear (mix balance, drum sound quality,
  timing feel), and the drum kits were designed by reasoning, not tuned by listening. Safari, Firefox,
  phones and tablets (touch, iOS audio unlock) and output latency on other devices were not tried.
- The export starts the engines fresh, so free-running LFOs can start at a different phase than in
  the live take. User `.wav` wavetables are not stored in the JSON project.
- Thermion models are not calibrated against measurements of a real device. Licence: AGPLv3.

## Listen

These clips are rendered offline by `anode_render_demo` through the real plug-in processor:
48 kHz / 24-bit, not normalised or post-processed.

| Clip | Preset | Waveform + spectrogram |
|---|---|---|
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
| **Presets** | 57 factory presets in 7 categories + Init: **Bass, Lead, Pad, Pluck, Keys, Strings & Brass, FX & Texture** (8 each). The header menu groups them by category, and < / > step through them in that order. All are level-matched; program changes are declicked. The host's program list stays flat, and the program numbers of v1.1's 17 presets are unchanged. |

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
- **Tests:** 56 core DSP checks and 246 plug-in-level checks, 0 failed. The plug-in count grew
  with the presets: each preset is checked for level, DC and peak, and every preset value for a
  valid parameter id and range.
- **Validators:** `auval -strict` passed. `pluginval` 1.0.4 at strictness 10 passes on the AU and
  the VST3 (macOS arm64) and on the VST3 (Windows x64); both run in GitHub Actions on every push
  and pull request. On the hosted macOS runner the GUI tests are skipped (`--skip-gui-tests`),
  because its virtual GPU driver aborts the "Editor Automation" test; they run on the Windows
  runner, and the full set including GUI tests passed on a real Apple Silicon Mac (2026-12-20).
  Steinberg's own VST3 `validator` has not been run.

## Install (prebuilt or self-built)

### macOS

- **Apple Silicon only.** The macOS build is arm64-only and has not been built or tested for
  Intel Macs.
- **Easiest: the installer, `Anode-v<version>-macOS-arm64.pkg`.** No Terminal is needed.
  1. Double-click it. The package is not signed, so macOS refuses the first time.
  2. Open **System Settings → Privacy & Security**, scroll down and click **Open Anyway** next to
     the Anode message, then confirm.
  3. In the installer, choose **Install for me only**; no admin password is needed. This installs
     `Anode.component` and `Anode.vst3` into `~/Library/Audio/Plug-Ins` and `Anode.app` into
     `~/Applications`.
  4. Quit and reopen the DAW (GarageBand: ⌘Q).

  Files installed by Installer carry no quarantine flag, so they load without the `xattr` step
  below. Checked by installing a package marked as downloaded with `installer` from the command
  line; the Gatekeeper prompt on double-click was not exercised on another Mac.
- **The bundles carry an ad-hoc signature, not a Developer ID, and are not notarised.** On the
  Mac that built them they load normally.
- **Copying the bundles from the zip by hand** works too, but on another Mac Gatekeeper will then
  warn or refuse to load them. If you trust the files, clear the quarantine flag after copying.
  Run it in **Terminal** as one line, without a leading `$`; `command not found` usually means
  part of the line was lost or a different program was run:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Anode.component ~/Library/Audio/Plug-Ins/VST3/Anode.vst3
```

- **GarageBand / Logic**: copy `Anode.component` to `~/Library/Audio/Plug-Ins/Components`, then
  pick *Audio Units → Ozda → Anode* as a software-instrument track's instrument.
- **FL Studio (Mac)**: copy `Anode.vst3` to `~/Library/Audio/Plug-Ins/VST3`, rescan plug-ins,
  and add it as a generator.
- **To load a wavetable**, drop a `.wav` onto OSC A or OSC B, or press **LOAD**.

### Windows x64

- **Where it comes from:** `Anode-v<version>-Windows-x64.zip`, built by the
  [`build-windows`](.github/workflows/build-windows.yml) workflow. It is attached to the run as
  an artifact and, for `v*` tags, to the GitHub Release.
- **VST3:** copy the **whole `Anode.vst3` folder** (it contains
  `Contents\x86_64-win\Anode.vst3`) to **`C:\Program Files\Common Files\VST3\`**, then rescan
  plug-ins in the host.
- **Standalone:** run `Anode.exe`.
- **The Windows files are not code-signed.** SmartScreen or the browser may warn ("unknown
  publisher") before `Anode.exe` runs or the zip is opened.
- **What is checked on Windows:** the workflow compiles with MSVC, runs the headless
  `dsp_tests` and validates the VST3 with pluginval (strictness 10) on the runner. The plug-in
  has not been played by hand in a Windows host; `auval`, `plugin_tests` and the RESULTS.md
  measurements are macOS-only.

## Build

Requirements:
- **macOS:** macOS 11+, Xcode command-line tools, CMake ≥ 3.22.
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

Requires Emscripten 7.0.5 and Node 22. `web/dsp/build.sh` writes `web/public/anode.wasm` and
`web/public/studio.wasm`; Vite builds both pages (`index.html`, `studio.html`) into `web/dist/`,
with relative paths so they work from any sub-path.

```bash
cd web && npm ci && npm run wasm && npm run build && npx vite preview --base /anode/
```

The pages are then at `http://localhost:4173/anode/` and `http://localhost:4173/anode/studio.html`. On every push to `main` that touches `web/`,
`src/dsp/` or `src/plugin/Presets.h`, `.github/workflows/deploy-pages.yml` does the same build
with emsdk 7.0.5 and publishes `web/dist/` to GitHub Pages. `npm run bench` reruns the Node
measurement in `results/wasm_bench.txt`, `npm run bench:studio` the one in
`results/studio_wasm_bench.txt` (the workflow also runs it and fails if a Studio channel is not
bit-identical to `anode.wasm`).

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
tools/              render_demo.cpp (anode_render_demo), make_macos_pkg.sh (the unsigned macOS installer)
```

**Real-time rules in `process()`:**
- no locks, no allocation, no file or system calls;
- flush-to-zero on;
- NaN/Inf parameters replaced by defaults, and every output passes the limiter's NaN guard;
- continuous parameters glide over 30 ms.

**Wavetables** reach the audio thread as immutable tables behind an atomic pointer. A replaced
user table is freed on the message thread 2 s later.

**Parameter IDs** are those of v1, plus `voice_mode` appended at the end, so v1 projects load
unchanged.

## Known limitations (v1.2)

- **Warp Bend and Asym at 100 %** still alias audibly on high notes: −25.6 and −41.1 dB worst
  over C3–C7. The 4x path is a compromise; 8x/16x was not added.
- **Warp CPU.** The warp oscillator path costs more than estimated: +11 to +14 points of budget
  on the heaviest patch. Patches with Warp Off are not affected.
- **Thermion 1x** does no oversampling, so drive aliases: −27 to −37 dB.
- **Mix 1 in the IIR modes** still runs the phase-matched dry path (0.3–0.6 % CPU) although it
  is not heard.
- **LFO-rate modulation** acts on each voice's own LFO. While host-synced and playing (retrigger
  off) the phase is locked to the bar grid, so rate modulation has no effect.
- **The editor** has a fixed size of 1060 × 660.
- **Validation:** loaded in GarageBand, but not systematically tested by hand in GarageBand or
  FL Studio. pluginval passes (see above); the Steinberg VST3 validator has not been run. In the
  AU, pluginval warns once that the current program is -1: the AU reports no preset ("Untitled")
  until the host picks one.
- **The 40 presets added in v1.2** were set up from their parameters and level-checked by
  `plugin_tests`; they were not auditioned by ear before release.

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
