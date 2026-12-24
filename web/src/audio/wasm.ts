// Thin typed wrapper around anode.wasm (web/dsp/anode_wasm.cpp). Used inside the AudioWorklet
// and inside the import Worker; neither fetches anything: the bytes come from the main thread.
//
// Memory growth: the module may grow its memory (table building, user-table buffers). Growing
// detaches every typed-array view of the old ArrayBuffer, so views are never cached by callers:
// `f32` re-wraps whenever memory.buffer has changed, and the module's own growth notification
// re-wraps eagerly as well.

export interface AnodeExports {
  memory: WebAssembly.Memory;
  _initialize?: () => void;
  anode_alloc(bytes: number): number;
  anode_free(ptr: number): void;
  anode_init(sampleRate: number, maxVoices: number): number;
  anode_num_tables(): number;
  anode_build_table(i: number): number;
  anode_tables_ready(): number;
  anode_table_name(i: number): number;
  anode_process(L: number, R: number, n: number): void;
  anode_note_on(note: number, velocity: number): void;
  anode_note_off(note: number): void;
  anode_all_notes_off(): void;
  anode_pitch_bend(v: number): void;
  anode_controller(cc: number, v: number): void;
  anode_channel_pressure(v: number): void;
  anode_panic(): void;
  anode_set_bpm(bpm: number): void;
  anode_param_count(): number;
  anode_param_id(i: number): number;
  anode_param_name(i: number): number;
  anode_param_kind(i: number): number;
  anode_param_min(i: number): number;
  anode_param_max(i: number): number;
  anode_param_default(i: number): number;
  anode_param_choice(i: number, k: number): number;
  anode_set_param(i: number, v: number): void;
  anode_get_param(i: number): number;
  anode_set_voice_mode(m: number): void;
  anode_set_max_voices(n: number): void;
  anode_preset_count(): number;
  anode_preset_name(i: number): number;
  anode_preset_category(i: number): number;
  anode_category_count(): number;
  anode_category_name(c: number): number;
  anode_browse_order(k: number): number;
  anode_load_preset(i: number): number;
  anode_preset_table(i: number, osc: number): number;
  anode_instrument_name(t: number): number;
  anode_instrument_length(): number;
  anode_instrument_frames(t: number, dest: number): number;
  anode_table_float_count(): number;
  anode_import_build(mono: number, length: number): number;
  anode_import_result(): number;
  anode_user_table_target(osc: number): number;
  anode_user_table_commit(osc: number): void;
  anode_get_scope(dest: number, count: number): void;
  anode_get_mod(dest: number): number;
  anode_get_frame_position(osc: number): number;
  anode_active_voices(): number;
  anode_latency_samples(): number;
  anode_get_wavetable_slice(osc: number, dest: number, points: number): number;
}

/** Parameter kinds, as spec::Kind in src/dsp/ParamSpec.h. */
export const Kind = { Linear: 0, Log: 1, Integer: 2, Choice: 3, OnOff: 4 } as const;
export type Kind = (typeof Kind)[keyof typeof Kind];

export interface ParamMeta {
  index: number;
  id: string;
  name: string;
  kind: Kind;
  min: number;
  max: number;
  def: number;
  choices: string[];
}

/** `tables`: the instrument wavetable (index and name) the preset plays on Osc A / B, if any. */
export interface PresetMeta { name: string; category: string; tables: ({ index: number; name: string } | null)[]; }

export interface EngineMeta {
  params: ParamMeta[];
  presets: PresetMeta[];
  categories: string[];
  browseOrder: number[];
  tableNames: string[];
  values: number[];
  sampleRate: number;
  latencySamples: number;
}

export class AnodeWasm {
  readonly x: AnodeExports;
  private view: Float32Array;

  private constructor(x: AnodeExports) {
    this.x = x;
    this.view = new Float32Array(x.memory.buffer);
  }

  static async create(bytes: ArrayBuffer): Promise<AnodeWasm> {
    const module = await WebAssembly.compile(bytes);
    let self: AnodeWasm | null = null;
    // Satisfy every import the module declares; the only one today is the growth notification.
    const imports: Record<string, Record<string, WebAssembly.ImportValue>> = {};
    for (const imp of WebAssembly.Module.imports(module)) {
      if (imp.kind !== 'function') continue;
      (imports[imp.module] ??= {})[imp.name] =
        imp.name === 'emscripten_notify_memory_growth' ? () => self?.rewrap() : () => 0;
    }
    const instance = await WebAssembly.instantiate(module, imports);
    const x = instance.exports as unknown as AnodeExports;
    x._initialize?.();
    self = new AnodeWasm(x);
    return self;
  }

  /** Float32 view of the whole memory, re-wrapped if memory.grow replaced the buffer. */
  get f32(): Float32Array {
    if (this.view.buffer !== this.x.memory.buffer) this.rewrap();
    return this.view;
  }

  rewrap(): void {
    this.view = new Float32Array(this.x.memory.buffer);
  }

  /** NUL-terminated ASCII string (TextDecoder is not available in every AudioWorkletGlobalScope). */
  cstr(ptr: number): string {
    const u8 = new Uint8Array(this.x.memory.buffer);
    let s = '';
    for (let i = ptr; ptr !== 0 && u8[i] !== 0; i++) s += String.fromCharCode(u8[i]);
    return s;
  }

  meta(sampleRate: number): EngineMeta {
    const x = this.x;
    const params: ParamMeta[] = [];
    for (let i = 0; i < x.anode_param_count(); i++) {
      const kind = x.anode_param_kind(i) as Kind;
      const max = x.anode_param_max(i);
      const choices: string[] = [];
      if (kind === Kind.Choice || kind === Kind.OnOff)
        for (let k = 0; k <= max; k++) choices.push(this.cstr(x.anode_param_choice(i, k)));
      params.push({
        index: i, id: this.cstr(x.anode_param_id(i)), name: this.cstr(x.anode_param_name(i)), kind,
        min: x.anode_param_min(i), max, def: x.anode_param_default(i), choices,
      });
    }
    const presets: PresetMeta[] = [];
    for (let i = 0; i < x.anode_preset_count(); i++)
      presets.push({ name: this.cstr(x.anode_preset_name(i)), category: this.cstr(x.anode_preset_category(i)), tables: [0, 1].map((osc) => {
        const index = x.anode_preset_table(i, osc);
        return index < 0 ? null : { index, name: this.cstr(x.anode_instrument_name(index)) };
      }) });
    const categories: string[] = [];
    for (let c = 0; c < x.anode_category_count(); c++) categories.push(this.cstr(x.anode_category_name(c)));
    const browseOrder: number[] = [];
    for (let k = 0; k < presets.length; k++) browseOrder.push(x.anode_browse_order(k));
    const tableNames: string[] = [];
    for (let t = 0; t <= x.anode_num_tables(); t++) tableNames.push(this.cstr(x.anode_table_name(t)));
    return { params, presets, categories, browseOrder, tableNames, values: this.values(), sampleRate, latencySamples: x.anode_latency_samples() };
  }

  values(): number[] {
    const v: number[] = [];
    for (let i = 0; i < this.x.anode_param_count(); i++) v.push(this.x.anode_get_param(i));
    return v;
  }
}
