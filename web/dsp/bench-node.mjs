// Measures web/public/anode.wasm under Node (same WebAssembly engine family as Chrome: V8).
//   node web/dsp/bench-node.mjs [path/to/anode.wasm] [--json out.json]
// Reports: module size, memory before/after table building, time per built-in table, per-block
// render time for every factory preset (notes, release tail, 10 s of silence), and a count of
// subnormal floats in the module's memory during the silent tail (denormal evidence that does not
// depend on the CPU: ARM runs subnormals at full speed, x86 may not).
import { readFileSync, writeFileSync } from 'node:fs';
import { gzipSync } from 'node:zlib';
import { performance } from 'node:perf_hooks';
import { fileURLToPath } from 'node:url';

const args = process.argv.slice(2);
const wasmPath = args.find((a) => a.endsWith('.wasm')) ?? fileURLToPath(new URL('../public/anode.wasm', import.meta.url));
const jsonOut = args.includes('--json') ? args[args.indexOf('--json') + 1] : null;

const bytes = readFileSync(wasmPath);
let growths = 0;
const { instance } = await WebAssembly.instantiate(bytes, {
  env: { emscripten_notify_memory_growth: () => { growths++; } },
});
const x = instance.exports;
x._initialize?.();
const mem = x.memory;
const MiB = (b) => (b / 1048576).toFixed(1);
const cstr = (p) => { const u = new Uint8Array(mem.buffer, p); let n = 0; while (u[n]) n++; return new TextDecoder().decode(u.subarray(0, n)); };

const report = { wasmBytes: bytes.length, wasmGzipBytes: gzipSync(bytes, { level: 9 }).length, node: process.version };
console.log(`anode.wasm: ${report.wasmBytes} B, gzip -9 ${report.wasmGzipBytes} B   (node ${process.version}, ${process.arch})`);
report.memoryInitial = mem.buffer.byteLength;

const SR = 48000, BLOCK = 128;
x.anode_init(SR, 8);

// ---- built-in tables
const tableMs = [];
for (let i = 0; i < x.anode_num_tables(); i++) {
  const t0 = performance.now();
  x.anode_build_table(i);
  tableMs.push(performance.now() - t0);
  console.log(`  table ${i} ${cstr(x.anode_table_name(i)).padEnd(15)} ${tableMs[i].toFixed(1)} ms`);
}
report.tableMs = tableMs;
report.tableMsTotal = tableMs.reduce((a, b) => a + b, 0);
report.memoryAfterTables = mem.buffer.byteLength;
report.growthsAfterTables = growths;
console.log(`  total ${report.tableMsTotal.toFixed(1)} ms; memory ${MiB(report.memoryInitial)} MiB -> ${MiB(mem.buffer.byteLength)} MiB, memory.grow events: ${growths}`);

// ---- render helpers
const L = x.anode_alloc(BLOCK * 4), R = x.anode_alloc(BLOCK * 4);
let view = null;
const out = () => { if (!view || view.buffer !== mem.buffer) view = new Float32Array(mem.buffer); return view; };
const budgetMs = (BLOCK / SR) * 1000;

/** Float32 bit patterns that are subnormal and were rewritten by one silent block: state that is
    recomputed every block while holding subnormals (the denormal cost on x86). Double state is
    scanned as 32-bit words too, so the count is an over-estimate, not an exact value count. */
function activeSubnormalsInOneBlock() {
  const before = new Uint32Array(mem.buffer).slice();
  x.anode_process(L, R, BLOCK);
  const after = new Uint32Array(mem.buffer);
  let n = 0;
  for (let i = 0; i < after.length; i++) { const v = after[i]; if ((v & 0x7f800000) === 0 && (v & 0x007fffff) !== 0 && v !== before[i]) n++; }
  return n;
}


function block() {
  const t0 = performance.now();
  x.anode_process(L, R, BLOCK);
  const dt = performance.now() - t0;
  const f = out(); let bad = 0, peak = 0;
  for (let i = 0; i < BLOCK; i++) { const a = f[(L >> 2) + i], b = f[(R >> 2) + i]; if (!Number.isFinite(a) || !Number.isFinite(b)) bad++; peak = Math.max(peak, Math.abs(a), Math.abs(b)); }
  return { dt, bad, peak };
}
const blocksFor = (s) => Math.round((s * SR) / BLOCK);
const stats = (a) => { const s = [...a].sort((p, q) => p - q); return { mean: a.reduce((p, q) => p + q, 0) / a.length, p99: s[Math.floor(0.99 * (s.length - 1))], max: s[s.length - 1] }; };

// warm-up and baseline: a fresh engine that never played (silence only)
for (let i = 0; i < 2000; i++) block();
const baselineSub = activeSubnormalsInOneBlock();
const baseline = stats(Array.from({ length: blocksFor(2) }, () => block().dt));
console.log(`\nbaseline (never played, silence): mean ${baseline.mean.toFixed(4)} ms/block, budget ${budgetMs.toFixed(3)} ms; subnormal words rewritten by one block: ${baselineSub}`);
report.baseline = { ...baseline, subnormals: baselineSub, budgetMs };

// ---- every preset: 2 s chord, release, then 10 s silence
const chord = [48, 55, 60, 64, 67, 72];
const rows = [];
const n = x.anode_preset_count();
for (let p = 0; p < n; p++) {
  x.anode_panic(); for (let i = 0; i < blocksFor(0.2); i++) block();
  x.anode_load_preset(p);
  for (let i = 0; i < blocksFor(0.1); i++) block();
  chord.forEach((k) => x.anode_note_on(k, 0.8));
  const play = [], tail = [], silence = [];
  let bad = 0, peak = 0;
  for (let i = 0; i < blocksFor(2); i++) { const r = block(); play.push(r.dt); bad += r.bad; peak = Math.max(peak, r.peak); }
  chord.forEach((k) => x.anode_note_off(k));
  for (let i = 0; i < blocksFor(2); i++) { const r = block(); tail.push(r.dt); bad += r.bad; }
  let lastPeak = 0;
  const silenceBySecond = [];
  for (let s = 0; s < 10; s++) {
    const sec = [];
    for (let i = 0; i < blocksFor(1); i++) { const r = block(); sec.push(r.dt); bad += r.bad; if (s === 9) lastPeak = Math.max(lastPeak, r.peak); }
    silence.push(...sec); silenceBySecond.push(stats(sec).mean);
  }
  const active = activeSubnormalsInOneBlock();
  const row = { preset: cstr(x.anode_preset_name(p)), category: cstr(x.anode_preset_category(p)), play: stats(play), releaseTail: stats(tail), silence: stats(silence),
    silenceFirstSecMean: silenceBySecond[0], silenceLastSecMean: silenceBySecond[9], activeSubnormalsAfter10s: active, nonFinite: bad, peak, lastSecondPeak: lastPeak };
  rows.push(row);
}
report.presets = rows;
report.growthsTotal = growths;
report.memoryFinal = mem.buffer.byteLength;

// ---- .wav import: Worker path (second instance builds, samples are copied over) must give the
// same table as the one-call path, and the time of one build is what the Worker spends.
{
  const { instance: wi } = await WebAssembly.instantiate(bytes, { env: { emscripten_notify_memory_growth() {} } });
  const y = wi.exports; y._initialize?.();
  const frames = 16, len = frames * 2048;
  const pcm = new Float32Array(len);
  for (let i = 0; i < len; i++) { const f = Math.floor(i / 2048), ph = (i % 2048) / 2048; pcm[i] = 0.6 * Math.sin(2 * Math.PI * ph + (f / frames) * 3 * Math.sin(6 * Math.PI * ph)); }
  const put = (inst, arr) => { const p = inst.anode_alloc(arr.length * 4); new Float32Array(inst.memory.buffer, p, arr.length).set(arr); return p; };
  const pw = put(y, pcm);
  const t0 = performance.now(); const used = y.anode_import_build(pw, len); const buildMs = performance.now() - t0;
  const count = y.anode_table_float_count();
  const transfer = new Float32Array(y.memory.buffer, y.anode_import_result(), count).slice(); // what the Worker posts
  const aTable = [...Array(x.anode_param_count()).keys()].find((i) => cstr(x.anode_param_id(i)) === 'a_table');
  x.anode_set_param(aTable, 8); // osc A table = User WAV
  new Float32Array(mem.buffer, x.anode_user_table_target(0), count).set(transfer);
  x.anode_user_table_commit(0);
  const slices = (inst) => { const n = 64 * 128, p = inst.anode_alloc(n * 4); inst.anode_get_wavetable_slice(0, p, 128); const r = new Float32Array(inst.memory.buffer, p, n).slice(); inst.anode_free(p); return r; };
  const viaWorker = slices(x);
  const pd = put(x, pcm); x.anode_import_wav(pd, len, 0); const direct = slices(x); x.anode_free(pd);
  let maxDiff = 0; for (let i = 0; i < direct.length; i++) maxDiff = Math.max(maxDiff, Math.abs(direct[i] - viaWorker[i]));
  report.import = { frames: used, buildMs, floats: count, transferBytes: count * 4, maxDiffWorkerVsDirect: maxDiff };
  console.log(`\n.wav import: ${used} frames built in ${buildMs.toFixed(1)} ms; transfer ${(count * 4 / 1048576).toFixed(2)} MiB; Worker path vs one-call path max |diff| = ${maxDiff}`);
  x.anode_set_param(aTable, 0);
}

const w = (s, k) => String(s).padEnd(k);
console.log(`\n${w('preset', 22)}${w('play mean/max ms', 20)}${w('silence mean/max', 20)}${w('sil 1st/10th s', 18)}${w('active sub', 13)}${w('nonfinite', 10)}peak`);
for (const r of rows)
  console.log(`${w(r.preset.slice(0, 21), 22)}${w(`${r.play.mean.toFixed(3)} / ${r.play.max.toFixed(3)}`, 20)}${w(`${r.silence.mean.toFixed(4)} / ${r.silence.max.toFixed(3)}`, 20)}${w(`${r.silenceFirstSecMean.toFixed(4)} / ${r.silenceLastSecMean.toFixed(4)}`, 18)}${w(r.activeSubnormalsAfter10s, 13)}${w(r.nonFinite, 10)}${r.peak.toFixed(3)}`);

const worst = (key, f) => rows.reduce((a, r) => (f(r) > f(a) ? r : a), rows[0]);
const wp = worst('play', (r) => r.play.mean), wm = worst('max', (r) => r.play.max), ws = worst('sub', (r) => r.activeSubnormalsAfter10s);
console.log(`\npresets: ${n}; worst mean while playing 6 notes: ${wp.play.mean.toFixed(3)} ms (${wp.preset}) = ${(100 * wp.play.mean / budgetMs).toFixed(1)} % of the ${budgetMs.toFixed(3)} ms block budget`);
console.log(`worst single block: ${wm.play.max.toFixed(3)} ms (${wm.preset}); most subnormal words rewritten by one block after 10 s of silence: ${ws.activeSubnormalsAfter10s} (${ws.preset}); non-finite samples: ${rows.reduce((a, r) => a + r.nonFinite, 0)}`);
console.log(`memory.grow events in total: ${growths}; final memory ${MiB(mem.buffer.byteLength)} MiB`);
if (jsonOut) writeFileSync(jsonOut, JSON.stringify(report, null, 2));
