import './style.css';
import { AnodeEngine, audioSupport, prefetchWasm, type SliceData } from './audio/engine';
import { SCOPE_SAMPLES } from './audio/protocol';
import { parseWav } from './audio/wav';
import type { ParamMeta } from './audio/wasm';
import { knob, segmented, select, toggle, type Control } from './ui/controls';
import { ComputerKeyboard, connectMidi, DEMO_LOOPS, midiSupported, Piano } from './ui/play';
import { Scope, WavetableView } from './ui/visuals';

const $ = <T extends HTMLElement>(sel: string) => document.querySelector<T>(sel)!;

// Knob id -> modulation destination (dsp::ModDest) for the live ring.
const MOD_RING: Record<string, number> = {
  a_pos: 1, a_warpamt: 3, a_level: 4, a_pan: 5, b_pos: 6, b_warpamt: 8, b_level: 9, b_pan: 10,
  sub_level: 12, noise_level: 13, flt_cutoff: 14, flt_res: 15, flt_drive: 16,
};

const overlay = $('#overlay');
const startButton = $<HTMLButtonElement>('#start');
const startStatus = $('#start-status');
const progressBar = $<HTMLDivElement>('#progress > div');

const unsupported = audioSupport();
if (unsupported !== null) {
  startButton.disabled = true;
  startStatus.textContent = unsupported;
} else {
  void prefetchWasm().catch((e: unknown) => { startStatus.textContent = String(e); });
}

startButton.addEventListener('click', async () => {
  startButton.disabled = true;
  try {
    const engine = await AnodeEngine.start(8, (done, total, label) => {
      startStatus.textContent = label;
      progressBar.style.width = `${Math.round((100 * done) / Math.max(1, total))}%`;
    });
    overlay.hidden = true;
    buildUi(engine);
  } catch (e) {
    startStatus.textContent = `Başlatılamadı: ${e instanceof Error ? e.message : String(e)}`;
    startButton.disabled = false;
  }
});

function buildUi(engine: AnodeEngine): void {
  const meta = engine.meta;
  const P = (id: string): ParamMeta => meta.params[engine.index(id)];
  const controls = new Map<string, Control>();
  const userTableNames: [string | null, string | null] = [null, null];

  const setParam = (id: string, v: number) => {
    engine.set(id, v);
    if (id === 'a_table') engine.requestSlice(0);
    if (id === 'b_table') engine.requestSlice(1);
    if (id === 'th_os') osWarning();
  };
  const add = (id: string, type: 'knob' | 'toggle' | 'select' | 'seg', label?: string): HTMLElement => {
    const p = P(id), v = engine.get(id), cb = (x: number) => setParam(id, x);
    const c = type === 'knob' ? knob(p, v, cb, label) : type === 'toggle' ? toggle(p, v, cb, label) : type === 'seg' ? segmented(p, v, cb, label) : select(p, v, cb, label);
    controls.set(id, c);
    return c.el;
  };
  const section = (title: string, cls = '', ...children: HTMLElement[]) => {
    const s = document.createElement('section');
    s.className = `module ${cls}`;
    const h = document.createElement('h2');
    h.lang = 'en'; // CSS uppercase with lang="tr" would turn "i" into "İ"
    h.textContent = title;
    const row = document.createElement('div');
    row.className = 'row';
    row.append(...children);
    s.append(h, row);
    return s;
  };

  // ---------------------------------------------------------------- top bar
  const presetSel = document.createElement('select');
  presetSel.id = 'preset';
  presetSel.setAttribute('aria-label', 'Preset');
  for (const cat of meta.categories) {
    const group = document.createElement('optgroup');
    group.label = cat;
    meta.browseOrder.filter((i) => meta.presets[i].category === cat).forEach((i) => group.append(new Option(meta.presets[i].name, String(i))));
    if (group.children.length > 0) presetSel.append(group);
  }
  let presetIndex = 0;
  const loadPreset = (i: number) => {
    presetIndex = i;
    presetSel.value = String(i);
    userTableNames[0] = userTableNames[1] = null;
    engine.loadPreset(i);
  };
  presetSel.addEventListener('change', () => loadPreset(Number(presetSel.value)));
  const stepPreset = (d: number) => {
    const order = meta.browseOrder, k = order.indexOf(presetIndex);
    loadPreset(order[(k + d + order.length) % order.length]);
  };
  $('#preset-prev').addEventListener('click', () => stepPreset(-1));
  $('#preset-next').addEventListener('click', () => stepPreset(1));
  $('#preset-slot').append(presetSel);
  $('#preset-count').textContent = `${meta.presets.length} preset · ${meta.categories.length} kategori`;

  const voicesSel = $<HTMLSelectElement>('#polyphony');
  voicesSel.addEventListener('change', () => engine.setMaxVoices(Number(voicesSel.value)));
  $('#voice-slot').append(add('voice_mode', 'seg', 'Mode'), add('glide', 'knob'), add('master', 'knob'));

  // ---------------------------------------------------------------- modules
  const oscPanel = (o: 0 | 1) => {
    const p = o === 0 ? 'a' : 'b';
    const table = select(P(`${p}_table`), engine.get(`${p}_table`), (x) => setParam(`${p}_table`, x), 'Table');
    controls.set(`${p}_table`, table);
    const wav = document.createElement('button');
    wav.type = 'button';
    wav.className = 'small';
    wav.textContent = 'WAV…';
    wav.title = '.wav dosyasını wavetable olarak yükle (veya bu panele sürükleyip bırak)';
    wav.addEventListener('click', () => pickWav(o));
    const s = section(`Osc ${o === 0 ? 'A' : 'B'}`, `osc osc-${p}`,
      add(`${p}_on`, 'toggle'), table.el, wav,
      add(`${p}_pos`, 'knob'), add(`${p}_warp`, 'select', 'Warp'), add(`${p}_warpamt`, 'knob', 'Warp Amt'),
      add(`${p}_uni`, 'knob'), add(`${p}_detune`, 'knob'), add(`${p}_oct`, 'knob', 'Oct'), add(`${p}_level`, 'knob'));
    s.dataset.osc = String(o);
    return s;
  };
  const tableLabels = (o: 0 | 1) => meta.tableNames.map((n, i) => (i === meta.tableNames.length - 1 && userTableNames[o] ? `User: ${userTableNames[o]}` : n));

  const thermionNote = document.createElement('p');
  thermionNote.className = 'warn';
  const osWarning = () => {
    thermionNote.textContent = Math.round(engine.get('th_os')) === 2
      ? '8x: en yüksek CPU yükü. Zayıf cihazlarda çıtırtı duyarsanız 4x seçin.'
      : '';
  };

  $('#modules').append(
    oscPanel(0), oscPanel(1),
    section('Sub / Noise', '', add('sub_on', 'toggle', 'Sub'), add('sub_oct', 'select', 'Oct'), add('sub_level', 'knob'),
      add('noise_on', 'toggle', 'Noise'), add('noise_type', 'select', 'Type'), add('noise_level', 'knob')),
    section('ZDF Filter', '', add('flt_on', 'toggle'), add('flt_type', 'seg', 'Mode'), add('flt_cutoff', 'knob'), add('flt_res', 'knob', 'Res'),
      add('flt_env', 'knob', 'Env'), add('flt_drive', 'knob', 'Drive'), add('flt_key', 'knob', 'Key')),
    section('Amp Env', '', add('amp_a', 'knob', 'A'), add('amp_d', 'knob', 'D'), add('amp_s', 'knob', 'S'), add('amp_r', 'knob', 'R'), add('amp_vel', 'knob', 'Vel')),
    section('Mod Env', '', add('menv_a', 'knob', 'A'), add('menv_d', 'knob', 'D'), add('menv_s', 'knob', 'S'), add('menv_r', 'knob', 'R')),
    section('LFO 1', '', add('lfo1_shape', 'select', 'Shape'), add('lfo1_rate', 'knob'), add('lfo1_sync', 'toggle', 'Sync'), add('lfo1_div', 'select', 'Div')),
    section('Thermion', 'thermion', add('th_on', 'toggle'), add('th_drive', 'knob'), add('th_tape', 'knob'), add('th_mix', 'knob'),
      add('th_os', 'seg', 'OS'), thermionNote),
    section('Chorus / Width', '', add('ch_mix', 'knob', 'Mix'), add('ch_rate', 'knob', 'Rate'), add('ch_depth', 'knob', 'Depth'), add('width', 'knob', 'Width')),
  );
  osWarning();

  const syncAll = () => {
    for (const [id, c] of controls) c.set(engine.get(id));
    for (const o of [0, 1] as const) (controls.get(o === 0 ? 'a_table' : 'b_table') as ReturnType<typeof select>).setNames(tableLabels(o));
    osWarning();
    engine.requestSlice(0);
    engine.requestSlice(1);
  };
  engine.onValues = syncAll;

  // ---------------------------------------------------------------- visuals
  const wtView = new WavetableView($<HTMLCanvasElement>('#wavetable'));
  const scope = new Scope($<HTMLCanvasElement>('#scope'), SCOPE_SAMPLES);
  const slices: [SliceData | null, SliceData | null] = [null, null];
  let viewOsc = 0;
  const showSlice = () => {
    const s = slices[viewOsc];
    const tableId = viewOsc === 0 ? 'a_table' : 'b_table';
    const label = `Osc ${viewOsc === 0 ? 'A' : 'B'} · ${tableLabels(viewOsc as 0 | 1)[Math.round(engine.get(tableId))]}`;
    wtView.setTable(s?.data ?? null, s?.frames ?? 0, s?.points ?? 0, s?.data ? label : `${label} (yüklü değil)`);
  };
  engine.onSlice = (s) => { slices[s.osc] = s; if (s.osc === viewOsc) showSlice(); };
  document.querySelectorAll<HTMLButtonElement>('[data-view-osc]').forEach((b) => b.addEventListener('click', () => {
    viewOsc = Number(b.dataset.viewOsc);
    document.querySelectorAll('[data-view-osc]').forEach((x) => x.setAttribute('aria-pressed', String(x === b)));
    showSlice();
  }));
  const voicesOut = $('#voices-active');
  engine.onTick = (t) => {
    scope.push(t.scope);
    // engine reports the frame position as 0 ... 1 (the WT Pos knob's range); idle: the knob itself
    const pos = t.voices > 0 ? t.frame[viewOsc] : engine.get(viewOsc === 0 ? 'a_pos' : 'b_pos');
    wtView.setLiveFrame(pos * 63);
    voicesOut.textContent = String(t.voices);
    for (const [id, dest] of Object.entries(MOD_RING)) controls.get(id)?.setMod?.(t.voices > 0 ? t.mods[dest] : null);
    document.querySelectorAll<HTMLElement>('.loop[aria-pressed="true"] .step').forEach((el) => { el.textContent = t.seqStep >= 0 ? `${t.seqStep + 1}` : ''; });
  };
  engine.onError = (m) => { $('#error').textContent = `Ses motoru hatası: ${m}`; };
  const frame = () => { wtView.draw(); scope.draw(); requestAnimationFrame(frame); };
  requestAnimationFrame(frame);

  // ---------------------------------------------------------------- playing
  let piano: Piano | null = null;
  const play = (note: number, on: boolean, velocity = 0.8) => {
    if (on) engine.noteOn(note, velocity); else engine.noteOff(note);
    piano?.light(note, on);
  };
  piano = new Piano(48, 76, play);
  $('#piano-slot').append(piano.el);
  const octaveOut = $('#octave');
  const kb = new ComputerKeyboard(play, (o) => { octaveOut.textContent = `C${o}`; });
  octaveOut.textContent = `C${kb.octave}`;

  const loopButtons: HTMLButtonElement[] = [];
  const stopLoops = () => { engine.stopLoop(); loopButtons.forEach((b) => b.setAttribute('aria-pressed', 'false')); };
  for (const loop of DEMO_LOOPS) {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = 'loop';
    b.setAttribute('aria-pressed', 'false');
    b.innerHTML = `<span>▶ ${loop.name}</span><span class="step"></span>`;
    b.title = `Preset: ${loop.preset}, ${loop.pattern.bpm} BPM`;
    b.addEventListener('click', () => {
      const playing = b.getAttribute('aria-pressed') === 'true';
      stopLoops();
      if (playing) return;
      const idx = meta.presets.findIndex((p) => p.name === loop.preset);
      if (idx >= 0) loadPreset(idx);
      engine.startLoop(loop.pattern);
      b.setAttribute('aria-pressed', 'true');
    });
    loopButtons.push(b);
    $('#loops').append(b);
  }
  const stop = document.createElement('button');
  stop.type = 'button';
  stop.className = 'loop stop';
  stop.textContent = '■ Durdur';
  stop.addEventListener('click', stopLoops);
  $('#loops').append(stop);

  $('#panic').addEventListener('click', () => {
    stopLoops(); kb.releaseAll(); piano?.releaseAll(); piano?.clearLights(); engine.panic();
  });

  const midiBox = $('#midi');
  if (midiSupported()) {
    const mb = document.createElement('button');
    mb.type = 'button';
    mb.className = 'small';
    mb.textContent = 'MIDI klavye bağla';
    mb.addEventListener('click', async () => {
      try {
        await connectMidi(engine, play, (names) => {
          midiBox.querySelector('.midi-status')!.textContent = names.length ? `MIDI: ${names.join(', ')}` : 'MIDI erişimi açık, cihaz bulunamadı';
        });
        mb.remove();
      } catch (e) {
        midiBox.querySelector('.midi-status')!.textContent = `MIDI izni alınamadı (${e instanceof Error ? e.message : String(e)})`;
      }
    });
    midiBox.prepend(mb);
  } else {
    midiBox.querySelector('.midi-status')!.textContent = 'Bu tarayıcı Web MIDI desteklemiyor (Chrome / Edge önerilir).';
  }

  // ---------------------------------------------------------------- .wav import
  const status = $('#import-status');
  const importFile = async (o: 0 | 1, file: File) => {
    status.textContent = `"${file.name}" okunuyor…`;
    try {
      const wav = parseWav(await file.arrayBuffer());
      status.textContent = `"${file.name}" wavetable'a çevriliyor…`;
      const frames = await engine.importTable(o, wav.mono);
      userTableNames[o] = file.name.replace(/\.wav$/i, '');
      syncAll();
      viewOsc = o;
      document.querySelectorAll('[data-view-osc]').forEach((x) => x.setAttribute('aria-pressed', String(Number((x as HTMLElement).dataset.viewOsc) === o)));
      status.textContent = `"${file.name}" → Osc ${o === 0 ? 'A' : 'B'}: ${frames} kare${wav.truncated ? ' (ilk 64 × 2048 örnek kullanıldı)' : ''}, ${wav.sampleRate} Hz, ${wav.channels} kanal.`;
    } catch (e) {
      status.textContent = `Yüklenemedi: ${e instanceof Error ? e.message : String(e)}`;
    }
  };
  const picker = document.createElement('input');
  picker.type = 'file';
  picker.accept = '.wav,audio/wav,audio/x-wav';
  picker.hidden = true;
  document.body.append(picker);
  let pickFor: 0 | 1 = 0;
  const pickWav = (o: 0 | 1) => { pickFor = o; picker.value = ''; picker.click(); };
  picker.addEventListener('change', () => { const f = picker.files?.[0]; if (f) void importFile(pickFor, f); });
  document.addEventListener('dragover', (e) => { e.preventDefault(); document.body.classList.add('dragging-file'); });
  document.addEventListener('dragleave', (e) => { if (e.relatedTarget === null) document.body.classList.remove('dragging-file'); });
  document.addEventListener('drop', (e) => {
    e.preventDefault();
    document.body.classList.remove('dragging-file');
    const f = e.dataTransfer?.files?.[0];
    if (!f) return;
    const panel = (e.target as HTMLElement).closest<HTMLElement>('.osc');
    void importFile(panel?.dataset.osc === '1' ? 1 : 0, f);
  });

  $('#app').hidden = false;
  loadPreset(meta.browseOrder[0]);
}
