// Messages between the main thread and the AudioWorklet (port.postMessage).

import type { EngineMeta } from './wasm';

export interface SeqNote { step: number; len: number; note: number; vel: number; }
export interface SeqPattern { bpm: number; steps: number; notes: SeqNote[]; }

export type ToWorklet =
  | { type: 'init'; wasm: ArrayBuffer; maxVoices: number }
  | { type: 'build-table'; index: number }
  | { type: 'param'; index: number; value: number }
  | { type: 'preset'; index: number }
  | { type: 'note-on'; note: number; velocity: number }
  | { type: 'note-off'; note: number }
  | { type: 'cc'; cc: number; value: number }
  | { type: 'bend'; value: number }
  | { type: 'pressure'; value: number }
  | { type: 'panic' }
  | { type: 'max-voices'; value: number }
  | { type: 'slice'; osc: number }
  | { type: 'user-table'; osc: number; samples: Float32Array }
  | { type: 'seq-start'; pattern: SeqPattern }
  | { type: 'seq-stop' };

export type FromWorklet =
  | { type: 'meta'; meta: EngineMeta }
  | { type: 'table-built'; index: number; ms: number }
  | { type: 'values'; values: number[] }
  | { type: 'slice'; osc: number; frames: number; points: number; data: Float32Array | null }
  | { type: 'user-table-ok'; osc: number }
  | { type: 'tick'; scope: Float32Array; mods: Float32Array; frame: [number, number]; voices: number; seqStep: number }
  | { type: 'error'; message: string };

export const SCOPE_SAMPLES = 1024;
export const SLICE_POINTS = 128;
export const NUM_MOD_DESTS = 20; // dsp::dstCount
