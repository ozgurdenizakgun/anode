// Knobs, switches and menus driven by the parameter table that anode.wasm reports (ParamSpec.h).

import { Kind, type ParamMeta } from '../audio/wasm';

// ---------------------------------------------------------------- value <-> knob position
export function toNorm(p: ParamMeta, v: number): number {
  if (p.max <= p.min) return 0;
  const n = p.kind === Kind.Log ? Math.log(v / p.min) / Math.log(p.max / p.min) : (v - p.min) / (p.max - p.min);
  return Math.min(1, Math.max(0, n));
}

export function fromNorm(p: ParamMeta, n: number): number {
  n = Math.min(1, Math.max(0, n));
  const v = p.kind === Kind.Log ? p.min * Math.pow(p.max / p.min, n) : p.min + n * (p.max - p.min);
  return p.kind === Kind.Integer || p.kind === Kind.Choice || p.kind === Kind.OnOff ? Math.round(v) : v;
}

// ---------------------------------------------------------------- display text (as the plug-in)
const pct = (v: number) => `${Math.round(v * 100)} %`;
const bipolar = (v: number) => `${v > 0 ? '+' : ''}${Math.round(v * 100)} %`;
const hz = (v: number) => (v >= 1000 ? `${(v / 1000).toFixed(2)} kHz` : `${v.toFixed(v < 10 ? 2 : 0)} Hz`);
const secs = (v: number) => (v < 1 ? `${Math.round(v * 1000)} ms` : `${v.toFixed(2)} s`);

export function formatValue(p: ParamMeta, v: number): string {
  if (p.choices.length > 0) return p.choices[Math.round(v)] ?? '';
  const id = p.id;
  if (id === 'glide') return v <= 0.0002 ? 'Off' : secs(v);
  if (/^(amp|menv)_[adr]$/.test(id)) return secs(v);
  if (id.endsWith('_rate') || id === 'flt_cutoff' || id === 'noise_tone') return hz(v);
  if (id === 'th_drive' || id === 'master') return `${v.toFixed(1)} dB`;
  if (id.endsWith('_fine')) return `${Math.round(v)} ct`;
  if (id.endsWith('_pan')) return Math.abs(v) < 0.005 ? 'C' : `${Math.round(Math.abs(v) * 100)} ${v < 0 ? 'L' : 'R'}`;
  if (p.kind === Kind.Integer) return `${v > 0 && (id.endsWith('_oct') || id.endsWith('_semi')) ? '+' : ''}${Math.round(v)}`;
  if (p.min < 0) return bipolar(v);
  if (id === 'width') return pct(v);
  return pct(v);
}

// ---------------------------------------------------------------- knob
export interface Control {
  readonly el: HTMLElement;
  set(value: number): void;
  /** Live modulation, in knob units (0 ... 1 offset); null hides the ring. */
  setMod?(offset: number | null): void;
}

const SIZE = 52, R = 20, START = 0.75 * Math.PI, SWEEP = 1.5 * Math.PI;
const arcPath = (a0: number, a1: number) => {
  const p = (a: number) => `${(SIZE / 2 + R * Math.cos(a)).toFixed(2)} ${(SIZE / 2 + R * Math.sin(a)).toFixed(2)}`;
  return `M ${p(a0)} A ${R} ${R} 0 ${a1 - a0 > Math.PI ? 1 : 0} 1 ${p(a1)}`;
};

export function knob(p: ParamMeta, initial: number, onChange: (v: number) => void, label = shortName(p)): Control {
  const el = document.createElement('div');
  el.className = 'knob';
  el.tabIndex = 0;
  el.setAttribute('role', 'slider');
  el.setAttribute('aria-label', p.name);
  el.innerHTML = `<svg viewBox="0 0 ${SIZE} ${SIZE}" width="${SIZE}" height="${SIZE}" aria-hidden="true">
      <path class="k-track" d="${arcPath(START, START + SWEEP)}"/>
      <path class="k-mod"/><path class="k-value"/><line class="k-pointer" x1="${SIZE / 2}" y1="${SIZE / 2}"/></svg>
    <div class="k-label">${label}</div><div class="k-text"></div>`;
  const valuePath = el.querySelector<SVGPathElement>('.k-value')!;
  const modPath = el.querySelector<SVGPathElement>('.k-mod')!;
  const pointer = el.querySelector<SVGLineElement>('.k-pointer')!;
  const text = el.querySelector<HTMLDivElement>('.k-text')!;
  const bipolarArc = p.min < 0 && p.max > 0;
  let value = initial, norm = toNorm(p, initial), mod: number | null = null;

  const draw = () => {
    const a = START + norm * SWEEP;
    const a0 = bipolarArc ? START + toNorm(p, 0) * SWEEP : START;
    valuePath.setAttribute('d', Math.abs(a - a0) < 1e-3 ? '' : arcPath(Math.min(a, a0), Math.max(a, a0)));
    pointer.setAttribute('x2', (SIZE / 2 + (R - 6) * Math.cos(a)).toFixed(2));
    pointer.setAttribute('y2', (SIZE / 2 + (R - 6) * Math.sin(a)).toFixed(2));
    if (mod !== null && Math.abs(mod) > 0.002) {
      const m = START + Math.min(1, Math.max(0, norm + mod)) * SWEEP;
      modPath.setAttribute('d', arcPath(Math.min(a, m), Math.max(a, m)));
    } else modPath.setAttribute('d', '');
    text.textContent = formatValue(p, value);
    el.setAttribute('aria-valuetext', text.textContent);
  };
  const commit = (n: number) => {
    const v = fromNorm(p, n);
    norm = p.kind === Kind.Integer ? toNorm(p, v) : Math.min(1, Math.max(0, n));
    if (v !== value) { value = v; onChange(v); }
    draw();
  };

  let dragStartY = 0, dragStartNorm = 0;
  el.addEventListener('pointerdown', (e) => {
    el.setPointerCapture(e.pointerId);
    dragStartY = e.clientY; dragStartNorm = norm;
    el.classList.add('dragging');
    e.preventDefault();
  });
  el.addEventListener('pointermove', (e) => {
    if (!el.hasPointerCapture(e.pointerId)) return;
    const range = e.shiftKey ? 900 : 180;
    commit(dragStartNorm + (dragStartY - e.clientY) / range);
  });
  const end = (e: PointerEvent) => { if (el.hasPointerCapture(e.pointerId)) el.releasePointerCapture(e.pointerId); el.classList.remove('dragging'); };
  el.addEventListener('pointerup', end);
  el.addEventListener('pointercancel', end);
  el.addEventListener('dblclick', () => commit(toNorm(p, p.def)));
  el.addEventListener('wheel', (e) => { e.preventDefault(); commit(norm - Math.sign(e.deltaY) * (e.shiftKey ? 0.002 : 0.02)); }, { passive: false });
  el.addEventListener('keydown', (e) => {
    const step = p.kind === Kind.Integer ? 1 / (p.max - p.min) : e.shiftKey ? 0.002 : 0.02;
    if (e.key === 'ArrowUp' || e.key === 'ArrowRight') { commit(norm + step); e.preventDefault(); e.stopPropagation(); }
    else if (e.key === 'ArrowDown' || e.key === 'ArrowLeft') { commit(norm - step); e.preventDefault(); e.stopPropagation(); }
  });

  draw();
  return {
    el,
    set(v) { value = v; norm = toNorm(p, v); draw(); },
    setMod(offset) { if (offset !== mod) { mod = offset; draw(); } },
  };
}

// ---------------------------------------------------------------- on/off
export function toggle(p: ParamMeta, initial: number, onChange: (v: number) => void, label = 'On'): Control {
  const el = document.createElement('button');
  el.type = 'button';
  el.className = 'toggle';
  el.textContent = label;
  el.title = p.name;
  const set = (v: number) => { el.setAttribute('aria-pressed', String(v >= 0.5)); };
  el.addEventListener('click', () => {
    const v = el.getAttribute('aria-pressed') === 'true' ? 0 : 1;
    set(v); onChange(v);
  });
  set(initial);
  return { el, set };
}

// ---------------------------------------------------------------- choice menu / segmented
export function select(p: ParamMeta, initial: number, onChange: (v: number) => void, label = shortName(p), names = p.choices): Control & { setNames(n: string[]): void } {
  const el = document.createElement('label');
  el.className = 'select';
  const caption = document.createElement('span');
  caption.textContent = label;
  const sel = document.createElement('select');
  sel.setAttribute('aria-label', p.name);
  const fill = (list: string[]) => {
    const cur = sel.value;
    sel.replaceChildren(...list.map((n, i) => new Option(n, String(i))));
    if (cur !== '') sel.value = cur;
  };
  fill(names);
  sel.value = String(Math.round(initial));
  sel.addEventListener('change', () => onChange(Number(sel.value)));
  if (label !== '') el.append(caption);
  el.append(sel);
  return { el, set(v) { sel.value = String(Math.round(v)); }, setNames: fill };
}

export function segmented(p: ParamMeta, initial: number, onChange: (v: number) => void, label = shortName(p)): Control {
  const el = document.createElement('div');
  el.className = 'segmented';
  el.setAttribute('role', 'radiogroup');
  el.setAttribute('aria-label', p.name);
  const cap = document.createElement('span');
  cap.className = 'seg-label';
  cap.textContent = label;
  el.append(cap);
  const buttons = p.choices.map((c, i) => {
    const b = document.createElement('button');
    b.type = 'button';
    b.textContent = c;
    b.setAttribute('role', 'radio');
    b.addEventListener('click', () => { set(i); onChange(i); });
    el.append(b);
    return b;
  });
  const set = (v: number) => buttons.forEach((b, i) => b.setAttribute('aria-checked', String(i === Math.round(v))));
  set(initial);
  return { el, set };
}

// ---------------------------------------------------------------- horizontal slider (mod matrix)
export function slider(p: ParamMeta, initial: number, onChange: (v: number) => void): Control {
  const el = document.createElement('label');
  el.className = 'hslider';
  const input = document.createElement('input');
  input.type = 'range';
  input.min = String(p.min); input.max = String(p.max); input.step = '0.01';
  input.setAttribute('aria-label', p.name);
  const out = document.createElement('output');
  const set = (v: number) => { input.value = String(v); out.textContent = formatValue(p, v); };
  input.addEventListener('input', () => {
    let v = Number(input.value);
    if (p.min < 0 && Math.abs(v) < 0.03) { v = 0; input.value = '0'; } // easy to find the centre again
    out.textContent = formatValue(p, v);
    onChange(v);
  });
  input.addEventListener('dblclick', () => { set(p.def); onChange(p.def); });
  el.append(input, out);
  set(initial);
  return { el, set };
}

/** One control of the given type, wired to `onChange`. */
export function control(type: 'knob' | 'toggle' | 'select' | 'seg' | 'slider', p: ParamMeta, v: number, onChange: (v: number) => void, label?: string): Control {
  switch (type) {
    case 'knob': return knob(p, v, onChange, label);
    case 'toggle': return toggle(p, v, onChange, label);
    case 'seg': return segmented(p, v, onChange, label);
    case 'slider': return slider(p, v, onChange);
    case 'select': return select(p, v, onChange, label);
  }
}

/** "Osc A WT Pos" -> "WT Pos", "Thermion Drive" -> "Drive", ... */
export function shortName(p: ParamMeta): string {
  return p.name.replace(/^(Osc [AB]|Sub|Noise|Thermion|Chorus|LFO \d|Amp|Mod) /, '').replace(/^Filter /, '');
}
