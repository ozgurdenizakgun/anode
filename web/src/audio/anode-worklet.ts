// AudioWorkletProcessor running Anode's DSP core (anode.wasm) on the audio rendering thread.
//
// - The .wasm bytes arrive from the main thread ('init'); nothing is fetched here.
// - process() never allocates: output pointers are fixed, typed-array views are reused and only
//   re-wrapped when memory.grow replaced the buffer, display data is copied into preallocated
//   arrays and posted ~40 times per second.
// - Allocating work (instantiation, building a table, installing a user table) happens in the
//   message handler. Tables are built before the page connects the node to the output.
// - The demo-loop sequencer runs here, sample-accurately: a block is rendered in segments that
//   end exactly at the next note event.

import { AnodeWasm } from './wasm';
import { NUM_MOD_DESTS, SCOPE_SAMPLES, SLICE_POINTS, type FromWorklet, type SeqPattern, type ToWorklet } from './protocol';

// ---- AudioWorkletGlobalScope (not part of lib.dom)
declare const sampleRate: number;
declare class AudioWorkletProcessor {
  readonly port: MessagePort;
  constructor(options?: unknown);
}
declare function registerProcessor(name: string, ctor: new (options?: unknown) => AudioWorkletProcessor): void;

const MAX_FRAMES = 4096; // render quantum is 128 today; the buffers allow larger ones
const TICK_HZ = 40;

interface SeqEvent { at: number; on: boolean; note: number; vel: number; step: number; }

class Sequencer {
  readonly events: SeqEvent[];
  readonly loopFrames: number;
  readonly stepFrames: number;
  cursor = 0;
  index = 0;
  readonly held = new Set<number>();

  constructor(p: SeqPattern, rate: number) {
    this.stepFrames = (rate * 60) / p.bpm / 4;
    this.loopFrames = Math.max(1, Math.round(p.steps * this.stepFrames));
    const ev: SeqEvent[] = [];
    for (const n of p.notes) {
      const on = Math.round(n.step * this.stepFrames) % this.loopFrames;
      const off = Math.round((n.step + n.len) * this.stepFrames - 0.002 * rate) % this.loopFrames; // 2 ms gap: repeated notes retrigger
      ev.push({ at: on, on: true, note: n.note, vel: n.vel, step: n.step });
      ev.push({ at: off, on: false, note: n.note, vel: 0, step: n.step });
    }
    ev.sort((a, b) => a.at - b.at || Number(a.on) - Number(b.on)); // offs before ons at the same time
    this.events = ev;
  }

  framesUntilNext(): number {
    return this.index < this.events.length ? this.events[this.index].at - this.cursor : this.loopFrames - this.cursor;
  }

  fireDue(w: AnodeWasm): void {
    while (this.index < this.events.length && this.events[this.index].at <= this.cursor) {
      const e = this.events[this.index++];
      if (e.on) { w.x.anode_note_on(e.note, e.vel); this.held.add(e.note); }
      else if (this.held.delete(e.note)) w.x.anode_note_off(e.note);
    }
  }

  advance(frames: number): void {
    this.cursor += frames;
    if (this.cursor >= this.loopFrames) { this.cursor -= this.loopFrames; this.index = 0; }
  }

  step(): number { return Math.floor(this.cursor / this.stepFrames); }
}

class AnodeProcessor extends AudioWorkletProcessor {
  private w: AnodeWasm | null = null;
  private L = 0;
  private R = 0;
  private scopePtr = 0;
  private slicePtr = 0;
  private seq: Sequencer | null = null;
  private framesSinceTick = 0;
  private readonly tickFrames = Math.round(sampleRate / TICK_HZ);
  // preallocated display data, posted (structured clone) at TICK_HZ
  private readonly scope = new Float32Array(SCOPE_SAMPLES);
  private readonly mods = new Float32Array(NUM_MOD_DESTS);

  constructor() {
    super();
    this.port.onmessage = (e: MessageEvent<ToWorklet>) => {
      try { this.handle(e.data); }
      catch (err) { this.post({ type: 'error', message: String(err) }); }
    };
  }

  private post(m: FromWorklet, transfer?: Transferable[]): void {
    this.port.postMessage(m, transfer ?? []);
  }

  private handle(m: ToWorklet): void {
    if (m.type === 'init') { void this.init(m.wasm, m.maxVoices); return; }
    const w = this.w;
    if (w === null) return;
    const x = w.x;
    switch (m.type) {
      case 'build-table': {
        const t0 = Date.now();
        x.anode_build_table(m.index);
        this.post({ type: 'table-built', index: m.index, ms: Date.now() - t0 });
        break;
      }
      case 'param': x.anode_set_param(m.index, m.value); break;
      case 'preset': x.anode_load_preset(m.index); this.post({ type: 'values', values: w.values() }); break;
      case 'note-on': x.anode_note_on(m.note, m.velocity); break;
      case 'note-off': x.anode_note_off(m.note); break;
      case 'cc': x.anode_controller(m.cc, m.value); break;
      case 'bend': x.anode_pitch_bend(m.value); break;
      case 'pressure': x.anode_channel_pressure(m.value); break;
      case 'max-voices': x.anode_set_max_voices(m.value); break;
      case 'panic': this.stopSeq(); x.anode_panic(); break;
      case 'slice': {
        const frames = x.anode_get_wavetable_slice(m.osc, this.slicePtr, SLICE_POINTS);
        const data = frames > 0 ? w.f32.slice(this.slicePtr >> 2, (this.slicePtr >> 2) + frames * SLICE_POINTS) : null;
        this.post({ type: 'slice', osc: m.osc, frames, points: SLICE_POINTS, data }, data ? [data.buffer] : []);
        break;
      }
      case 'user-table': {
        const count = x.anode_table_float_count();
        if (m.samples.length !== count) throw new Error(`user table has ${m.samples.length} floats, expected ${count}`);
        const target = x.anode_user_table_target(m.osc); // may grow memory: f32 below re-wraps
        if (target === 0) throw new Error('no memory for the user table');
        w.f32.set(m.samples, target >> 2);
        x.anode_user_table_commit(m.osc);
        this.post({ type: 'user-table-ok', osc: m.osc });
        break;
      }
      case 'seq-start':
        this.stopSeq();
        x.anode_set_bpm(m.pattern.bpm);
        this.seq = new Sequencer(m.pattern, sampleRate);
        break;
      case 'seq-stop': this.stopSeq(); break;
    }
  }

  private stopSeq(): void {
    const w = this.w;
    if (this.seq !== null && w !== null) {
      for (const n of this.seq.held) w.x.anode_note_off(n);
      w.x.anode_all_notes_off(); // no note of the loop can stay stuck
    }
    this.seq = null;
  }

  private async init(bytes: ArrayBuffer, maxVoices: number): Promise<void> {
    const w = await AnodeWasm.create(bytes);
    const x = w.x;
    x.anode_init(sampleRate, maxVoices);
    this.L = x.anode_alloc(MAX_FRAMES * 4);
    this.R = x.anode_alloc(MAX_FRAMES * 4);
    this.scopePtr = x.anode_alloc(SCOPE_SAMPLES * 4);
    this.slicePtr = x.anode_alloc(64 * SLICE_POINTS * 4);
    this.w = w;
    this.post({ type: 'meta', meta: w.meta(sampleRate) });
  }

  private render(w: AnodeWasm, outL: Float32Array, outR: Float32Array, start: number, count: number): void {
    w.x.anode_process(this.L, this.R, count);
    const f = w.f32;
    const l = this.L >> 2, r = this.R >> 2;
    for (let i = 0; i < count; i++) {
      outL[start + i] = f[l + i];
      outR[start + i] = f[r + i];
    }
  }

  process(_inputs: Float32Array[][], outputs: Float32Array[][]): boolean {
    const w = this.w;
    const out = outputs[0];
    if (w === null || out === undefined || out.length === 0) return true;
    const outL = out[0], outR = out.length > 1 ? out[1] : out[0];
    const n = Math.min(outL.length, MAX_FRAMES);

    let done = 0;
    while (done < n) {
      const seq = this.seq;
      if (seq === null) { this.render(w, outL, outR, done, n - done); done = n; break; }
      // > 0 unless the next event is due now (cursor < loopFrames after every advance)
      const until = seq.framesUntilNext();
      if (until <= 0) { seq.fireDue(w); continue; }
      const seg = Math.min(n - done, until);
      this.render(w, outL, outR, done, seg);
      seq.advance(seg);
      done += seg;
    }

    this.framesSinceTick += n;
    if (this.framesSinceTick >= this.tickFrames) {
      this.framesSinceTick = 0;
      const x = w.x;
      x.anode_get_scope(this.scopePtr, SCOPE_SAMPLES);
      const f = w.f32, s0 = this.scopePtr >> 2;
      for (let i = 0; i < SCOPE_SAMPLES; i++) this.scope[i] = f[s0 + i];
      for (let d = 0; d < NUM_MOD_DESTS; d++) this.mods[d] = x.anode_get_mod(d);
      this.post({
        type: 'tick', scope: this.scope, mods: this.mods,
        frame: [x.anode_get_frame_position(0), x.anode_get_frame_position(1)],
        voices: x.anode_active_voices(), seqStep: this.seq !== null ? this.seq.step() : -1,
      });
    }
    return true;
  }
}

registerProcessor('anode', AnodeProcessor);
