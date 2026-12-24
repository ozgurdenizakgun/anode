// Web Worker that turns mono PCM into a finished Anode wavetable (FFT, band-limited mips) with
// its own instance of the same anode.wasm, so the AudioWorklet never blocks on it (one build
// takes ~20 ms, measured in web/dsp/bench-node.mjs). The result is posted as a transferable
// Float32Array; the page hands it on to the worklet, which only copies it in.

import { AnodeWasm } from './wasm';

export type ToImportWorker =
  | { type: 'init'; wasm: ArrayBuffer }
  | { type: 'build'; id: number; mono: Float32Array }
  | { type: 'instrument'; id: number; index: number };

export type FromImportWorker =
  | { type: 'ready' }
  | { type: 'built'; id: number; frames: number; samples: Float32Array }
  | { type: 'failed'; id: number; message: string };

interface WorkerScope {
  postMessage(message: FromImportWorker, transfer?: Transferable[]): void;
  onmessage: ((e: MessageEvent<ToImportWorker>) => void) | null;
}
const scope = self as unknown as WorkerScope;

let wasm: AnodeWasm | null = null;
let inputPtr = 0, inputCapacity = 0;

scope.onmessage = async (e) => {
  const m = e.data;
  if (m.type === 'init') {
    wasm = await AnodeWasm.create(m.wasm);
    scope.postMessage({ type: 'ready' });
    return;
  }
  if (wasm === null) {
    scope.postMessage({ type: 'failed', id: m.id, message: 'import worker not initialised' });
    return;
  }
  const x = wasm.x;
  const length = m.type === 'build' ? m.mono.length : x.anode_instrument_length();
  if (length > inputCapacity) {
    if (inputPtr !== 0) x.anode_free(inputPtr);
    inputCapacity = length;
    inputPtr = x.anode_alloc(inputCapacity * 4);
  }
  if (m.type === 'build') wasm.f32.set(m.mono, inputPtr >> 2);
  else x.anode_instrument_frames(m.index, inputPtr);
  const frames = x.anode_import_build(inputPtr, length);
  if (frames <= 0) {
    scope.postMessage({ type: 'failed', id: m.id, message: 'the file is too short (at least 8 samples needed)' });
    return;
  }
  const start = x.anode_import_result() >> 2;
  const samples = wasm.f32.slice(start, start + x.anode_table_float_count());
  scope.postMessage({ type: 'built', id: m.id, frames, samples }, [samples.buffer]);
};
