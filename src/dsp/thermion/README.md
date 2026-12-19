# Vendored Thermion DSP

These headers come from the author's own `thermion-dsp` project (commit `07917cd`, namespace
`apd`), licensed under the GNU AGPLv3. Anode reuses them through `../ThermionStage.h`, which
adapts parameters, smoothing, buffer sizes and the sleep / wake logic.

| File | Content | State |
|---|---|---|
| `KorenTriode.h` | Koren 12AX7 plate current + Dempwolf/Zoelzer grid current, analytic derivatives | unchanged |
| `TriodeStage.h` | Common-cathode stage, trapezoidal rule, damped Newton-Raphson (≤ 8 iterations) | unchanged |
| `JilesAthertonTape.h` | Jiles-Atherton hysteresis integrated with RK4, self-demagnetisation | unchanged |
| `EmphasisFilter.h` | Matched pre/de-emphasis shelves around the tape | unchanged |
| `HalfBandFilters.h` | Kaiser FIR (linear phase) and elliptic polyphase IIR half-band cascades | **web build only**: subnormal flush (see below); native code unchanged. Anode's warp oscillator also uses the IIR designs |
| `Oversampler.h` | Half-band cascade for 2x ... 8x | unchanged |
| `AutoGain.h`, `MathUtils.h` | Slow dry/wet loudness matching; helpers | unchanged |
| `AnalogEngine.h` | Full chain, latency-aligned dry path, 5 ms fade on oversampling changes | **patched for Anode** (see below) |

"Unchanged" was verified by `diff` against `thermion-dsp` at `07917cd` on 2026-12-19.

## Anode patches in `AnalogEngine.h`

Every changed line is marked `// ANODE PATCH`. Measurements are in `RESULTS.md` §2.3 and §3.

1. **Pre-filter.** An 8th-order Butterworth (4 RBJ biquads) at `min(20 kHz, 0.415·fs)` sits in
   front of the oversampler. It is active only when oversampling > 1x and is applied
   identically to the dry path, so that Mix < 1 does not comb-filter. It removes the
   near-Nyquist partial whose upsampling image intermodulated in the triode into the audio band:
   the −42 dB aliasing floor of v1 at 4x / 8x.
2. **Wet path sleep.** `setWetActive(false)` skips the oversampler, tube and tape while the dry
   delay line keeps running, so the latency never changes. `setWetActive(true)` clears the wet
   chain and re-settles the triode. The owner keeps Mix at 0 for a pre-roll before fading in.
3. **Phase-matched dry path (IIR modes).** The dry signal goes through an identical half-band up
   / down round trip, with no processing in between, while the wet path is awake. It is
   crossfaded with the plain delayed dry over 30 ms. `isDryMatchIdle()` tells the owner when
   that crossfade has finished, so the stage can go to sleep. This removes the −14 to −20 dB
   notch at 16–17 kHz that Mix 0.5 had in the IIR modes, a notch that was already present in
   v1.

## Web build patch (`ANODE_FLUSH_DENORMALS`)

WebAssembly has no flush-to-zero mode. Without it, and without the fused multiply-add that the
native arm64 build uses, the recursive IIR half-band all-pass sections (`HalfBandFilters.h`) and
the Butterworth pre-filter biquads (`AnalogEngine.h`) settle into a subnormal limit cycle once
the input is silent: measured with `web/dsp/bench-node.mjs`, 11 to 1321 subnormal words were
rewritten by every silent block, 10 s after the last note. `web/dsp/build.sh` defines
`ANODE_FLUSH_DENORMALS=1`, which sets those filter states to 0 below 1e-30 (-600 dBFS); after
that, 3 to 21 remain, the same pattern as the native build. The macro defaults to 0, so the
native plug-in compiles to identical machine code (checked by disassembly on 2026-12-20). Lines
marked `// ANODE PATCH`.

## Calibration

The models are **not calibrated against measurements of a particular physical device**; the
coefficients are typical published 12AX7 / ferric-oxide values.
