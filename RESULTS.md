# Anode v1.1 – v1.4: measured results

**v1.4** (2026-12-24) adds 61 presets of live instruments and the wavetables they use; the DSP code is
unchanged. In the WebAssembly build the 57 older presets are bit-identical to v1.3 (4-note chord,
largest difference 0). `dsp_tests` 56 checks, `plugin_tests` 823 checks (822 as Intel code: one switch fewer needed the close look), 0 failed. The preset-switch
check (§4) now looks at the three seams of a switch when a window is over its limit: with the fade
removed on purpose it still fails. The sounds were set by measurement (level, pitch, decay, spectrum),
not by ear.

**v1.3** (2026-12-21) changes no DSP code. It adds Intel code to the macOS build, a resizable editor and
preset files. All suites were run again on the universal build, natively and as Intel code under
Rosetta 2 (`results/x86_64/`): `dsp_tests` 56 checks, `plugin_tests` 568 checks, 0 failed; `auval
-strict` and pluginval 1.0.4 (strictness 10, GUI tests included, AU and VST3) passed on both. No real
Intel Mac was used. The aliasing, transition and CPU figures below are still the v1.1 / v1.2 ones.

v1.2 changes only the preset library (§5), the preset-switch check (§4) and packaging. The DSP is
unchanged, so §2, §3 and §6–§8 are the v1.1 measurements; `dsp_tests` was re-run on v1.2 with the
same result (56 checks, 0 failed).

Everything below was produced by the programs in `tests/` and `tools/` on **Apple M6, macOS 27.0,
Apple Clang 21, Release build, arm64** on 2026-12-19. Nothing here is estimated. Re-run the
commands in the README to reproduce the numbers; they will differ on other hardware.

Raw outputs live in `results/`:

| File | Produced by |
|---|---|
| `dsp_tests.txt`, `aliasing.json`, `aliasing_nonlinear.json`, `thermion_mix_response.json`, `click_tests.json`, `table_switch.json` | `dsp_tests` |
| `aliasing_nonlinear_v1.json`, `thermion_mix_response_before_drymatch.json`, `cpu_v1.json` | the same measurements on the v1 code, kept as the baseline |
| `plugin_tests.txt`, `plugin_tests.json`, `presets_audit.json` | `plugin_tests` |
| `cpu.json`, `cpu.txt` | `bench_cpu` |
| `auval.txt` | `auval` |
| `pluginval_macos_au.txt`, `pluginval_macos_vst3.txt`, `pluginval_windows_vst3.txt` | pluginval 1.0.4 in GitHub Actions (`build-macos`, `build-windows`) |
| `aliasing_probes.txt` | the diagnosis runs behind §2.3 |

**Every aliasing number states its condition.** The plain (unwarped) saw, the warped oscillator
and the oscillator through Thermion are three different measurements; do not compare a figure
from one with a figure from another.

## 1. Test suites

| Suite | Checks | Result |
|---|---|---|
| `dsp_tests` (JUCE-free core) | 56 (the 35 of v1, unchanged, + 21 new) | **0 failed** |
| `plugin_tests` (real `AnodeAudioProcessor`) | 61 in v1.1; 244 in v1.2; **246** after the on/off parameter fix (per-preset checks × 57 presets, preset definitions, host parameter restore); **568** in v1.3 (projects of older versions, preset files, editor size); **823** in v1.4 (118 presets, instrument tables) | **0 failed** |
| `auval -strict -v aumu Ande Ozda` | — | **AU VALIDATION SUCCEEDED** (local and in `build-macos`) |
| `pluginval` 1.0.4, strictness 10: AU and VST3, macOS arm64 (GitHub Actions, macOS 15) | 95 parameter-state cases + the standard test list | **SUCCESS** (one warning in the AU: current program -1, see below) |
| `pluginval` 1.0.4, strictness 10: VST3, Windows x64 (GitHub Actions) | same | **SUCCESS** |
| Steinberg `validator` (VST3) | — | not installed or built: **not run** |

The plug-in has not been played by hand in GarageBand or FL Studio in this session.

**What pluginval found.** The first run failed "Plugin state restoration" on the VST3 (5 of 95
cases on macOS, 7 on Windows; the AU passed). Every failure was an on/off parameter:
`juce::AudioParameterBool` keeps the raw value a host writes (for example 0.86), while the saved
state holds 1, so after restoring the state the host read 0.86 back instead of 1. The switch
itself always acted correctly (≥ 0.5 = on); only the value reported to the host was wrong. The
ten on/off parameters are now a two-entry choice that snaps every edit to 0 or 1, still reported
as a boolean to AU hosts. The saved value (0 / 1) and the range are the same as before, so
projects from earlier versions load the same values; this follows from the identical range and
is tested since v1.3 with projects saved by v1.1.0, v1.2.0 and v1.2.1 (`tests/fixtures/`): all 94
parameters, the program and an embedded user wavetable are restored. `plugin_tests` now repeats pluginval's sequence
for every parameter (8 random host edits each, then a state restore) and failed on all ten on/off
parameters before the fix.

**The AU warning.** pluginval reads the AU's current program before changing programs. A JUCE AU
reports no preset (number -1, "Untitled") until the host selects one, so pluginval prints a
warning; it is not a failed test.

### Core checks carried over from v1 (unchanged)

| Test | Result |
|---|---|
| Mip band-limit: energy above each level's harmonic budget | ≤ −151 dB at every level |
| SVF at the cutoff, resonance 0 | LP12 / LP24 / HP12 −3.01 dB, BP 0.00 dB, LP24 at 10·fc −85.5 dB |
| Zero allocation: `operator new` counted over 3000 × 512-sample blocks with notes, CC1 / CC64, parameter, oversampling, Thermion on/off and voice-mode changes | **0 allocations** |
| Stability fuzz: 20 s of random parameters, resonance 1, master +12 dB, NaN/Inf inputs | 0 non-finite samples, peak 0.96604 (ceiling 0.96605 = −0.3 dBFS) |
| Tails: 12 notes released, 5 s later | 0 voices, peak 5.35·10⁻¹⁵ |
| Determinism | bit-identical renders |

Limits of these checks: the allocation counter sees C++ `new` / `delete`, not raw `malloc`. The
DSP code contains no `malloc` / `calloc` / `realloc` calls; `grep` finds none.

## 2. Aliasing (48 kHz, 65 536-point Blackman-Harris FFT, non-harmonic energy 20 Hz – 18 kHz)

### 2.1 Plain saw, no warp: the oscillator's own figure

| Range | Worst |
|---|---|
| MIDI 24–108 (C1–C8) | **−87.1 dB** (at C1) |
| C3–C7 | −92.2 dB |
| Same saw from a single full-band table (no mipmaps), for comparison | −11.7 to −41.8 dB |

**The README's "−87 dB" is this condition only.** It is not a figure for warped oscillators or
for the oscillator through Thermion. Folded partials above 18 kHz are allowed by design, so the
band stops there. Aliases that land within ±8 bins of a true harmonic cannot be separated by this
method.

How v1 reached −87 dB is recorded in its tables: Hermite interpolation and 32 points per harmonic
(5.25 MB per table).

![aliasing](docs/aliasing.png)

### 2.2 Warped oscillator and Thermion: worst over C3–C7

| Condition | v1 | v1.1 |
|---|---|---|
| Plain saw (reference) | −92.2 | −92.2 |
| Warp Bend 50 % | −26.6 | **−45.6** |
| Warp Bend 100 % | −12.4 | **−25.6** |
| Warp Sync 50 % | −29.0 | **−57.5** |
| Warp Sync 100 % | −87.1 | −90.1 |
| Warp Mirror 50 % | −38.1 | **−66.6** |
| Warp Mirror 100 % | −45.9 | **−93.7** |
| Warp Asym 50 % | −33.3 | **−61.6** |
| Warp Asym 100 % | −18.2 | **−41.1** |
| Table Sine Fold, frame 32 / 63 | −90.0 / −88.5 | −90.0 / −88.5 |
| Saw → Thermion 1x, 12 / 24 dB | −36.9 / −26.5 | −36.9 / −26.5 |
| Saw → Thermion 4x IIR, 12 / 24 dB | −42.3 / −41.6 | **−66.0 / −60.4** |
| Saw → Thermion 8x IIR, 12 / 24 dB | −41.9 / −41.5 | **−75.8 / −79.3** |
| Saw → Thermion 8x FIR, 12 / 24 dB | −42.7 / −49.7 | **−75.5 / −76.8** |

All values are in dB. The full C1–C8 data is in `results/aliasing_nonlinear*.json`.

**Limits:**
- **Bend and Asym at 100 %** stay at −25.6 and −41.1 dB, even with the 4x oscillator path. The
  phase warp creates partials far above Nyquist, and the 4x path only removes part of them.
  8x or 16x was deliberately not added.
- **Thermion 1x** is unchanged. It has no oversampling, so the triode's harmonics fold back.
- **Sync 100 % at C8** reads 0 dB. This is a degenerate case: the synced fundamental is above
  Nyquist. It is not included in the C3–C7 column.

![aliasing, nonlinear](docs/aliasing_nonlinear.png)

### 2.3 What changed in v1.1

- **Warp oscillator path, 4x.** It runs while Warp ≠ Off, rendered at 4x and decimated with
  Thermion's elliptic IIR half-bands (2 stages). The decimation is inside the oscillator, so the
  latency reported to the host does not change. Filter state is preallocated per voice and
  unison lane. A mode change crossfades old → new over 64 samples (§4).
- **Thermion pre-filter.** An 8th-order Butterworth at `min(20 kHz, 0.415·fs)` runs only when
  oversampling > 1x.
  - Cause of the old −42 dB floor: the oscillator's highest partial and the upsampler's image of
    it, e.g. 23.68 and 24.32 kHz at note 102, intermodulate in the triode into an audible 640 Hz.
    The probes that isolated this are in `results/aliasing_probes.txt`.
  - **Deviation from the requested design:** the filter runs on the **dry and wet** paths, not
    only on wet. Wet-only made Mix 0.5 comb-filter, measured −45 dB at 16 kHz in 8x FIR. The
    same filter on both paths restores v1's Mix response.

## 3. Thermion Mix < 1: dry / wet phase match

The figure is the Mix 0.5 level minus the mean of Mix 0 and Mix 1, for −30 dBFS sines.

| | 14 kHz | 16 kHz | 17 kHz | 18 kHz | 19 kHz |
|---|---|---|---|---|---|
| 4x IIR, v1 / before the fix | −4.5 | **−14.3** | **−19.7** | −6.9 | −1.9 |
| 4x IIR, v1.1 | −0.4 | −0.5 | −0.5 | −0.5 | −0.6 |
| 8x IIR, v1 / before the fix | −5.2 | **−17.5** | **−15.6** | −5.8 | −1.5 |
| 8x IIR, v1.1 | −0.4 | −0.5 | −0.5 | −0.5 | −0.6 |
| 8x FIR (unchanged) | −0.4 | −0.5 | −0.5 | −0.5 | −0.6 |
| 1x (unchanged) | −0.6 | −0.8 | −0.9 | −1.1 | −1.3 |

All values are in dB. The deepest dip anywhere is now −1.49 dB, at 1x and 20 kHz.

**Cause.** The IIR half-bands have non-linear phase, while the dry path was only delayed.

**Fix.** In the IIR modes the dry signal goes through an identical up / down round trip, with
no processing in between, and is crossfaded in over 30 ms.

**Sleep.** At Mix 0 or with Thermion off, the tube, tape and oversampler sleep, and so does the
dry round trip. Only the latency-aligned delay keeps running, so the reported latency never
changes.

**Wake-up.** The stage clears its state and runs a pre-roll of latency + 50 ms at Mix 0 before
fading in. The plain dry signal and the phase-matched one are crossfaded during those 30 ms;
this leaves no measurable step (§4).

**Cost.** The extra round trip alone costs **0.31 %** of the budget at 4x and **0.58 %** at 8x,
for stereo. It also runs at Mix 1, where its output is not heard.

## 4. Clicks and transitions

The metric is the largest |y[n] − y[n−1]| during the change, divided by the same signal's
largest step when steady. 1.0 means no discontinuity.

| Change | Worst ratio |
|---|---|
| 16 notes at once (12 voices, 4 stolen with a 3 ms fade) | 0.94 |
| Oversampling 1x → 4x → 8x → 1x (IIR) | 1.00 |
| Filter IIR ↔ FIR at 4x and 8x | 1.04 |
| Mix 0 → 0.5 → 0 → 1 (sleep / wake), 4x / 8x × IIR / FIR | 1.00–1.007 |
| Thermion on → off → on (4x IIR, Mix 0.7) | 1.00 |
| Warp mode changes (all four modes) | step 0.521 vs 0.526 steady |
| Thermion off: sleep and wake | steps 0.0195 / 0.0196 vs 0.0196 steady; RMS 0.2500 → 0.2500 |
| Legato / Mono second note | normalised step 0.992 / 0.978 (smooth sine ≤ 1) |
| **Preset switching**, v1.1: 35 switches 53 ms apart, chord held (`plugin_tests`) | **1.116** |
| **Preset switching**, v1.2: 115 switches over all 57 presets, twice | 1.361 (Sync Lead → PWM Strings), **signal content, not the switch**: see below |

The first five rows are in `results/click_tests.json`.

**Preset switching.** A program change now fades the old preset out over 5 ms with its own
parameters, switches at zero gain and fades the new one in over 5 ms. MIDI sent in the same
block goes to the new preset.

**Measured without this fade (v1 behaviour), the ratio was 1.131.** The engine's per-parameter
smoothing already prevents most steps, so the fade's measured benefit is small. It is kept
because switching the filter type, the tables and the voice mode at zero gain is safe by
construction.

The preset-switch metric compares the 10 ms switch window with the 1500 samples before and
after it. An earlier version compared against each preset's steady state in isolation. It
reported 7x, which turned out to be the previous preset's release tails and attacks, not the
switch.

**v1.2: a window over the limit is re-rendered without the switch.** With 57 presets one window
crossed the 1.25 limit: Sync Lead → PWM Strings on the second pass, ratio 1.361. The largest step
in it is at +14 samples, while the old preset is still at almost full gain. Rendering the same
sequence with that one program change left out gives the same window a step of **0.4092**, against
**0.4055** with the switch, so the step is Sync Lead's own waveform after the chord re-press. The
check therefore now fails a window only if its step is more than 5 % above the same window
without the switch. The 1.25 ratio still selects the windows that are examined; it was not
raised.

## 5. Presets

`results/presets_audit.json`, **57 presets in v1.2** (17 in v1.1). Each preset plays the same chord, C3 E3 G3 C4 at
velocity 0.8 (mono presets play C4), held 2 s, then 1 s of release.

The level is the loudest 400 ms RMS window. Held RMS (0.25–2 s) is also listed, but it is unfair
to plucks and sweeps: Fold Pluck's held RMS is −67 dB.

| | Result |
|---|---|
| | v1.1 (17 presets) | v1.2 (57 presets) |
|---|---|---|
| Median level | −14.4 dBFS | −15.6 dBFS |
| Spread around the median | **−4.8 … +4.8 dB** (v1: −26.9 … +4.6) | **−4.3 … +5.9 dB**; the 40 new presets −4.3 … +2.4 |
| DC | ≤ 2.0·10⁻⁴ everywhere | ≤ 2.6·10⁻⁴ everywhere |
| Highest peak | −1.07 dBFS (Mirror Bell) | −0.71 dBFS (Random Bleeps) |
| Limiter active (> 0.1 dB gain reduction) | 0 % of blocks in every preset | 0 % of blocks in every preset |

The v1.2 median is 1.2 dB lower, so four v1.1 presets now sit above +4.8 dB: Thermion Drive Demo
+5.9, Analog Brass +5.8, PWM Strings +5.2, Harmonic Organ +4.7. Their settings were not changed,
so that existing projects sound the same.

**v1.2 library.** 40 presets were added after the 17 of v1.1, whose program numbers do not move.
Each preset has a category; the editor's menu groups them, and < / > step through them by
category:

| Category | Presets |
|---|---|
| Init | Init |
| Bass | Tube Reese Bass, Wobble Bass 1/8, Acid Squelch, Sub 808, Deep Sine Sub, Growl Bass, Square Pluck Bass, Rubber Bass |
| Lead | Anode Supersaw, Sync Lead, Thermion Drive Demo, Thermion Screamer, Square Lead, FM Glass Lead, Vowel Lead, Mirror Lead |
| Pad | Vowel Pad, Tape Choir, Warm Saw Pad, Glass Atmosphere, Harmonic Drift, Tube Swell, PWM Dream, Dark Choir |
| Pluck | Fold Pluck, Saw Pluck, Glass Pluck, Sync Pluck, Mallet, Harp Pluck, Kalimba, Tube Pluck |
| Keys | Glass Keys, Harmonic Organ, Mirror Bell, Electric Keys, Soft Piano, Tine Bell, Drawbar Organ, Clav Funk |
| Strings & Brass | PWM Strings, Analog Brass, Analog Strings, Slow Strings, Brass Stab, Horn Section, Synth Cello, Octave Brass |
| FX & Texture | Dust Noise Sweep, Riser Sweep, Wind, Random Bleeps, Tape Warble, Metallic Drone, Sub Drop, Glitch Gate |

How they were levelled: the first audit put 14 of the 40 more than 6 dB from the median, and the
Master of each was set from the measured difference. Raising short plucks to the median then put
Saw Pluck, Sync Pluck, Harp Pluck and Random Bleeps into the limiter (0.4–2.5 % of blocks), so
those were lowered again until the limiter stayed at 0 %. The new presets were **not auditioned by
ear**; only these measurements were made.

`plugin_tests` also checks every preset value: the parameter id exists, the value lies in the
parameter's range, no parameter is set twice, the category is known, and the first 17 program
numbers still match v1.1. All of these pass.

**v1.1 changes:**
- Sync Lead, Fold Pluck and Tape Choir: Master −6 → 0 dB.
- Dust Noise Sweep was −26.9 dB from the median. Master is now +6 dB, noise 0.8 → 1.0, and the
  band-pass moved from 600 Hz / res 0.6 to 1800 Hz / res 0.15. **Its sound changed**: it is now
  a wider noise sweep.
- **Voice modes:** Tube Reese Bass, Sync Lead and Acid Squelch are Legato; Wobble Bass is Mono.
  Their glide values were already in v1.
- **New, appended as #17:** Sub 808. The first 16 program numbers are unchanged.

## 6. Plug-in-level checks (`plugin_tests`)

| Check | Result |
|---|---|
| State round trip: APVTS + an embedded user `.wav` (91 KB of XML) → a fresh processor | 94 / 94 parameters within 10⁻⁶ (largest difference 1.2·10⁻⁷, from float log mappings); table identical frame by frame |
| Same MIDI through both processors, with legato, glide and ±12 pitch bend | largest sample difference **1.19·10⁻⁷**, output peak 0.45 |
| Async `.wav` import: time until `requestWavetableFile()` returns | **0.003 ms** |
| Async import: time until the table is applied | 51 ms (background thread, then the 20 Hz timer) |
| Message thread during the import (2 ms timer) | 22 callbacks, largest gap 3.8 ms, never blocked |

## 7. Wavetable switching (`table_switch.json`)

| | Time |
|---|---|
| v1: rebuild on the message thread at every table change | 11.7–21.2 ms (mean 17.9) |
| v1.1: read a prebuilt table, audio thread, one atomic load | **0.34 ns** |
| v1.1: all 8 built-ins built once on a background thread at start-up | 147 ms |

**Memory.** Each built-in table takes 5 251 328 B (5.0 MiB); all 8 together take 42.0 MB
(40.1 MiB). There is one copy per process, shared by every Anode instance.

**Correctness.** Cached tables are byte-identical to fresh builds.

## 8. CPU (`bench_cpu`)

The benchmark uses 512-sample blocks at 48 kHz, a 10.667 ms budget, a single thread, 200
warm-up blocks and 2000 timed blocks per scenario.

**"Heavy"** = 12 voices × (7 + 7 unison lanes) + sub + pink noise, LP24 with drive, 6 mod slots
and chorus. **Both oscillators use Warp Bend 0.3**, unless the row says Warp Off.

| Scenario | v1 | v1.1 | v1.1 p99 |
|---|---|---|---|
| Init patch, 1 note | 5.8 % | 6.0 % | 6.5 % |
| Init patch, 12 notes | 7.8 % | 8.0 % | 8.6 % |
| Heavy, Thermion off | 10.1 % | 21.3 % | 22.2 % |
| Heavy, Thermion on, **Mix 0 (asleep)** | — | 21.5 % | 22.3 % |
| Heavy, Thermion 1x | 10.1 % | 23.4 % | 24.4 % |
| Heavy, Thermion 4x IIR / FIR | 15.0 / 15.2 % | 28.6 / 28.5 % | 30.2 / 29.8 % |
| Heavy, Thermion 8x IIR / FIR | 21.0 / 21.0 % | 34.7 / 34.3 % | 36.7 / 36.3 % |
| Heavy, Thermion 8x IIR, Mix 0.5 | — | 34.9 % | 36.7 % |
| Heavy, **Warp Off** (plain osc), Thermion off | — | 3.3 % | 3.7 % |
| Heavy, **Warp Off** (plain osc), Thermion 8x IIR | — | 16.5 % | 18.2 % |

**The v1.1 plan estimated "+9 %" for the warp oversampling. The measurement says otherwise: on
the heavy patch the increase is +11.2 to +13.7 points.**

- Almost all of it is the 4x Bend path. Bend costs about 2× the other warp modes per sample
  because of its `pow`. It already runs in single precision (261 → 201 ns per 7-lane sample, with
  identical aliasing).
- The estimate had been made with Sync.
- Patches with Warp Off take the unchanged plain loop and pay nothing.
- Thermion's sleep works: Mix 0 costs the same as Thermion off (21.5 vs 21.3 %).

![cpu](docs/cpu.png)

## 9. Demo clips (`anode_render_demo`)

The clips are 48 kHz / 24-bit stereo WAV, rendered offline through the real processor with fixed
MIDI phrases and the demo's tempo. They are not normalised or post-processed.

| Clip | Preset | Length | Peak | RMS |
|---|---|---|---|---|
| `docs/demos/anode_sub_808.wav` | Sub 808 | 7.7 s | −7.0 dBFS | −16.6 dBFS |
| `docs/demos/anode_reese_bass.wav` | Tube Reese Bass | 8.5 s | −6.2 | −11.6 |
| `docs/demos/anode_vowel_pad.wav` | Vowel Pad | 12.0 s | −5.2 | −17.3 |
| `docs/demos/anode_sync_lead.wav` | Sync Lead | 8.0 s | −8.5 | −16.1 |

Each clip has a waveform + spectrogram PNG next to it.

In `anode_sync_lead.png` the broadband lines at 5.9 s and 6.6 s are mod-wheel moves that sweep
the sync table by 13 frames in 30 ms. They are not clicks: the largest sample step there is
smaller than in the surrounding signal (0.165 vs 0.175–0.275).

## 10. About the Thermion stage

Thermion's 12AX7 model (Koren triode, Newton-Raphson circuit solve) and tape model
(Jiles-Atherton, RK4) use typical published coefficients. **They are not calibrated against
measurements of any specific physical tube, amplifier or tape machine**, and no claim of matching
one is made.
