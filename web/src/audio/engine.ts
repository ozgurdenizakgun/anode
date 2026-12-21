// Main-thread side of the engine: AudioContext, the worklet node, table building at start-up,
// the .wav import Worker, and a small event hub for the UI.

import workletUrl from './anode-worklet.ts?worker&url';
import type { FromImportWorker, ToImportWorker } from './import-worker';
import type { FromWorklet, SeqPattern, ToWorklet } from './protocol';
import type { EngineMeta } from './wasm';
import { L } from '../ui/i18n';

export type TickData = Extract<FromWorklet, { type: 'tick' }>;
export type SliceData = Extract<FromWorklet, { type: 'slice' }>;

/** Fetched relative to the page, so it works under any sub-path (/anode/ on GitHub Pages). */
const WASM_URL = new URL('anode.wasm', document.baseURI).href;

let wasmBytes: Promise<ArrayBuffer> | null = null;
/** Starts the download early (no user gesture needed for fetch). */
export function prefetchWasm(): Promise<ArrayBuffer> {
  wasmBytes ??= fetch(WASM_URL).then((r) => {
    if (!r.ok) throw new Error(`anode.wasm: HTTP ${r.status}`);
    return r.arrayBuffer();
  }).catch((e: unknown) => { wasmBytes = null; throw e; }); // a failed download can be retried
  return wasmBytes;
}

export function audioSupport(): string | null {
  if (typeof AudioContext === 'undefined') return L('Bu tarayıcı Web Audio API desteklemiyor.', 'This browser has no Web Audio API.');
  if (typeof AudioWorkletNode === 'undefined') return L('Bu tarayıcı AudioWorklet desteklemiyor (veya sayfa güvenli bir bağlamda, https:// ya da localhost, açılmadı).', 'This browser has no AudioWorklet (or the page is not in a secure context: https:// or localhost).');
  if (typeof WebAssembly === 'undefined') return L('Bu tarayıcı WebAssembly desteklemiyor.', 'This browser has no WebAssembly.');
  return null;
}

/** Phones and tablets suspend (iOS: "interrupt") the context when the page goes to the background
    or a call comes in; the next touch, click or key resumes it. */
export function keepRunning(ctx: AudioContext): void {
  const wake = () => { if (ctx.state !== 'running' && ctx.state !== 'closed') void ctx.resume().catch(() => undefined); };
  for (const type of ['pointerdown', 'pointerup', 'keydown']) window.addEventListener(type, wake, { capture: true, passive: true });
  document.addEventListener('visibilitychange', () => { if (!document.hidden) wake(); });
}

export class AnodeEngine {
  readonly ctx: AudioContext;
  readonly node: AudioWorkletNode;
  readonly meta: EngineMeta;
  readonly values: number[];
  private readonly idIndex = new Map<string, number>();
  onTick: ((t: TickData) => void) | null = null;
  onSlice: ((s: SliceData) => void) | null = null;
  onValues: (() => void) | null = null;
  onError: ((message: string) => void) | null = null;
  private importer: Promise<Worker> | null = null;
  private importId = 0;
  private readonly pendingImports = new Map<number, { resolve: (v: { frames: number; samples: Float32Array }) => void; reject: (e: Error) => void }>();
  private readonly userTableWaiters = new Map<number, () => void>();

  private constructor(ctx: AudioContext, node: AudioWorkletNode, meta: EngineMeta) {
    this.ctx = ctx;
    this.node = node;
    this.meta = meta;
    this.values = [...meta.values];
    meta.params.forEach((p) => this.idIndex.set(p.id, p.index));
    node.port.onmessage = (e: MessageEvent<FromWorklet>) => this.receive(e.data);
  }

  /** Must be called from a user gesture (click / key / touch): creates and resumes the context. */
  static async start(maxVoices: number, progress: (done: number, total: number, label: string) => void): Promise<AnodeEngine> {
    const ctx = new AudioContext({ latencyHint: 'interactive' });
    const resumed = ctx.resume(); // inside the gesture, before any await
    progress(0, 1, L('WebAssembly indiriliyor', 'Downloading WebAssembly'));
    const bytes = await prefetchWasm();
    await ctx.audioWorklet.addModule(workletUrl);
    const node = new AudioWorkletNode(ctx, 'anode', { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2] });

    const meta = await new Promise<EngineMeta>((resolve, reject) => {
      node.port.onmessage = (e: MessageEvent<FromWorklet>) => {
        if (e.data.type === 'meta') resolve(e.data.meta);
        else if (e.data.type === 'error') reject(new Error(e.data.message));
      };
      const msg: ToWorklet = { type: 'init', wasm: bytes.slice(0), maxVoices };
      node.port.postMessage(msg);
    });

    // Built-in tables, one message each, before the node is connected (no audible glitch).
    const total = meta.tableNames.length - 1;
    for (let i = 0; i < total; i++) {
      progress(i, total, `Wavetable ${i + 1}/${total}: ${meta.tableNames[i]}`);
      await new Promise<void>((resolve) => {
        node.port.onmessage = (e: MessageEvent<FromWorklet>) => { if (e.data.type === 'table-built') resolve(); };
        const msg: ToWorklet = { type: 'build-table', index: i };
        node.port.postMessage(msg);
      });
    }
    progress(total, total, L('Hazır', 'Ready'));
    const engine = new AnodeEngine(ctx, node, meta);
    node.connect(ctx.destination);
    await resumed;
    keepRunning(ctx);
    return engine;
  }

  private send(m: ToWorklet, transfer: Transferable[] = []): void {
    this.node.port.postMessage(m, transfer);
  }

  private receive(m: FromWorklet): void {
    switch (m.type) {
      case 'tick': this.onTick?.(m); break;
      case 'slice': this.onSlice?.(m); break;
      case 'values':
        m.values.forEach((v, i) => { this.values[i] = v; });
        this.onValues?.();
        break;
      case 'user-table-ok': this.userTableWaiters.get(m.osc)?.(); this.userTableWaiters.delete(m.osc); break;
      case 'error': this.onError?.(m.message); break;
      default: break;
    }
  }

  index(id: string): number {
    const i = this.idIndex.get(id);
    if (i === undefined) throw new Error(`unknown parameter ${id}`);
    return i;
  }

  get(id: string): number { return this.values[this.index(id)]; }

  set(id: string, value: number): void {
    const i = this.index(id);
    this.values[i] = value;
    this.send({ type: 'param', index: i, value });
  }

  loadPreset(index: number): void { this.send({ type: 'preset', index }); }
  noteOn(note: number, velocity = 0.8): void { this.send({ type: 'note-on', note, velocity }); }
  noteOff(note: number): void { this.send({ type: 'note-off', note }); }
  controller(cc: number, value: number): void { this.send({ type: 'cc', cc, value }); }
  pitchBend(value: number): void { this.send({ type: 'bend', value }); }
  pressure(value: number): void { this.send({ type: 'pressure', value }); }
  panic(): void { this.send({ type: 'panic' }); }
  setMaxVoices(n: number): void { this.send({ type: 'max-voices', value: n }); }
  requestSlice(osc: number): void { this.send({ type: 'slice', osc }); }
  startLoop(pattern: SeqPattern): void { this.send({ type: 'seq-start', pattern }); }
  stopLoop(): void { this.send({ type: 'seq-stop' }); }

  // ---- .wav import: Worker builds, worklet installs
  private importWorker(): Promise<Worker> {
    this.importer ??= prefetchWasm().then((bytes) => new Promise<Worker>((resolve, reject) => {
      const worker = new Worker(new URL('./import-worker.ts', import.meta.url), { type: 'module' });
      worker.onerror = (e) => reject(new Error(e.message || 'import worker failed to start'));
      worker.onmessage = (e: MessageEvent<FromImportWorker>) => {
        const m = e.data;
        if (m.type === 'ready') { resolve(worker); return; }
        const p = this.pendingImports.get(m.id);
        if (p === undefined) return;
        this.pendingImports.delete(m.id);
        if (m.type === 'built') p.resolve({ frames: m.frames, samples: m.samples });
        else p.reject(new Error(m.message));
      };
      const msg: ToImportWorker = { type: 'init', wasm: bytes.slice(0) };
      worker.postMessage(msg);
    }));
    return this.importer;
  }

  /** Builds a wavetable from mono PCM off the audio thread and installs it on oscillator `osc`. */
  async importTable(osc: number, mono: Float32Array): Promise<number> {
    if (mono.length < 8) throw new Error(L('Dosya çok kısa (en az 8 örnek gerekli).', 'The file is too short (at least 8 samples needed).'));
    const worker = await this.importWorker();
    const id = ++this.importId;
    const built = await new Promise<{ frames: number; samples: Float32Array }>((resolve, reject) => {
      this.pendingImports.set(id, { resolve, reject });
      const msg: ToImportWorker = { type: 'build', id, mono };
      worker.postMessage(msg, [mono.buffer]);
    });
    await new Promise<void>((resolve) => {
      this.userTableWaiters.set(osc, resolve);
      this.send({ type: 'user-table', osc, samples: built.samples }, [built.samples.buffer]);
    });
    this.set(osc === 0 ? 'a_table' : 'b_table', this.meta.tableNames.length - 1); // "User WAV"
    return built.frames;
  }
}
