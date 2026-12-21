// The ways to play: on-screen piano (mouse / touch), computer keyboard, Web MIDI, demo loops.
// Every source keeps track of the notes it holds and releases them when it loses focus, so no
// note stays stuck.

import type { SeqPattern } from '../audio/protocol';
import { L } from './i18n';

type NoteFn = (note: number, on: boolean, velocity?: number) => void;

// ---------------------------------------------------------------- on-screen piano
export class Piano {
  readonly el: HTMLDivElement;
  private readonly keys = new Map<number, HTMLDivElement>();
  private readonly pointerNote = new Map<number, number>();
  private readonly lit = new Map<number, number>(); // note -> number of sources holding it

  constructor(lo: number, hi: number, private readonly play: NoteFn) {
    this.el = document.createElement('div');
    this.el.className = 'piano';
    this.el.setAttribute('aria-label', L('Ekran piyanosu', 'On-screen piano'));
    const black = new Set([1, 3, 6, 8, 10]);
    const whites = [...Array(hi - lo + 1).keys()].map((i) => lo + i).filter((n) => !black.has(n % 12));
    const ww = 100 / whites.length;
    let wi = 0;
    for (let n = lo; n <= hi; n++) {
      const k = document.createElement('div');
      k.dataset.note = String(n);
      if (black.has(n % 12)) {
        k.className = 'key black';
        k.style.left = `${(wi - 0.32) * ww}%`;
        k.style.width = `${ww * 0.64}%`;
      } else {
        k.className = 'key white';
        k.style.left = `${wi * ww}%`;
        k.style.width = `${ww}%`;
        if (n % 12 === 0) k.textContent = `C${Math.floor(n / 12) - 1}`;
        wi++;
      }
      this.keys.set(n, k);
      this.el.append(k);
    }
    const noteAt = (e: PointerEvent): number | null => {
      const t = document.elementFromPoint(e.clientX, e.clientY) as HTMLElement | null;
      const n = t?.dataset.note;
      return n === undefined ? null : Number(n);
    };
    const velocityAt = (e: PointerEvent, note: number): number => {
      const k = this.keys.get(note)!.getBoundingClientRect();
      return 0.45 + 0.5 * Math.min(1, Math.max(0, (e.clientY - k.top) / k.height)); // lower on the key = louder
    };
    this.el.addEventListener('pointerdown', (e) => {
      const n = noteAt(e);
      if (n === null) return;
      this.el.setPointerCapture(e.pointerId);
      this.pointerNote.set(e.pointerId, n);
      this.play(n, true, velocityAt(e, n));
      e.preventDefault();
    });
    this.el.addEventListener('pointermove', (e) => {
      const held = this.pointerNote.get(e.pointerId);
      if (held === undefined) return;
      const n = noteAt(e);
      if (n === null || n === held) return;
      this.play(held, false);
      this.pointerNote.set(e.pointerId, n);
      this.play(n, true, velocityAt(e, n)); // glissando
    });
    const up = (e: PointerEvent) => {
      const held = this.pointerNote.get(e.pointerId);
      if (held === undefined) return;
      this.pointerNote.delete(e.pointerId);
      this.play(held, false);
    };
    this.el.addEventListener('pointerup', up);
    this.el.addEventListener('pointercancel', up);
    this.el.addEventListener('lostpointercapture', up);
  }

  releaseAll(): void {
    for (const n of this.pointerNote.values()) this.play(n, false);
    this.pointerNote.clear();
  }

  /** Highlight from any source (piano, keyboard, MIDI). */
  light(note: number, on: boolean): void {
    const c = Math.max(0, (this.lit.get(note) ?? 0) + (on ? 1 : -1));
    this.lit.set(note, c);
    this.keys.get(note)?.classList.toggle('down', c > 0);
  }

  clearLights(): void {
    this.lit.clear();
    this.keys.forEach((k) => k.classList.remove('down'));
  }
}

// ---------------------------------------------------------------- computer keyboard
const KEY_TO_SEMITONE: Record<string, number> = {
  KeyA: 0, KeyW: 1, KeyS: 2, KeyE: 3, KeyD: 4, KeyF: 5, KeyT: 6, KeyG: 7, KeyY: 8, KeyH: 9, KeyU: 10, KeyJ: 11, KeyK: 12,
};

export class ComputerKeyboard {
  octave = 4; // A = C4 (MIDI 60)
  private readonly held = new Map<string, number>();

  constructor(private readonly play: NoteFn, private readonly onOctave: (o: number) => void) {
    window.addEventListener('keydown', (e) => this.down(e));
    window.addEventListener('keyup', (e) => this.up(e));
    window.addEventListener('blur', () => this.releaseAll());
    document.addEventListener('visibilitychange', () => { if (document.hidden) this.releaseAll(); });
  }

  private ignore(e: KeyboardEvent): boolean {
    const t = e.target as HTMLElement | null;
    return e.metaKey || e.ctrlKey || e.altKey || (t !== null && (t.tagName === 'INPUT' || t.tagName === 'SELECT' || t.tagName === 'TEXTAREA' || t.isContentEditable));
  }

  private down(e: KeyboardEvent): void {
    if (this.ignore(e)) return;
    if (e.code === 'KeyZ' || e.code === 'KeyX') {
      if (!e.repeat) { this.octave = Math.min(7, Math.max(1, this.octave + (e.code === 'KeyX' ? 1 : -1))); this.onOctave(this.octave); }
      e.preventDefault();
      return;
    }
    const s = KEY_TO_SEMITONE[e.code];
    if (s === undefined) return;
    e.preventDefault();
    if (e.repeat || this.held.has(e.code)) return;
    const note = (this.octave + 1) * 12 + s;
    this.held.set(e.code, note);
    this.play(note, true, 0.8);
  }

  private up(e: KeyboardEvent): void {
    const note = this.held.get(e.code);
    if (note === undefined) return;
    this.held.delete(e.code);
    this.play(note, false);
  }

  releaseAll(): void {
    for (const n of this.held.values()) this.play(n, false);
    this.held.clear();
  }
}

// ---------------------------------------------------------------- Web MIDI (Chrome / Edge / Firefox)
export function midiSupported(): boolean {
  return typeof navigator !== 'undefined' && 'requestMIDIAccess' in navigator;
}

/** Where MIDI messages other than notes go: controllers 0 ... 1, bend -1 ... 1, pressure 0 ... 1. */
export interface MidiTarget { controller(cc: number, value: number): void; pitchBend(value: number): void; pressure(value: number): void; }

/** Asks for MIDI access (call from a click: the browser shows a permission prompt). */
export async function connectMidi(engine: MidiTarget, play: NoteFn, onDevices: (names: string[]) => void): Promise<void> {
  const access = await navigator.requestMIDIAccess({ sysex: false });
  const held = new Set<number>();
  const onMessage = (e: MIDIMessageEvent) => {
    const d = e.data;
    if (d === null || d.length < 2) return;
    const status = d[0] & 0xf0, a = d[1], b = d.length > 2 ? d[2] : 0;
    if (status === 0x90 && b > 0) { held.add(a); play(a, true, b / 127); }
    else if (status === 0x80 || (status === 0x90 && b === 0)) { if (held.delete(a)) play(a, false); }
    else if (status === 0xb0) {
      engine.controller(a, b / 127);
      if (a === 120 || a === 123) { for (const n of held) play(n, false); held.clear(); }
    } else if (status === 0xe0) engine.pitchBend((((b << 7) | a) - 8192) / 8192);
    else if (status === 0xd0) engine.pressure(a / 127);
  };
  const attach = () => {
    const names: string[] = [];
    access.inputs.forEach((input) => { input.onmidimessage = onMessage; names.push(input.name ?? 'MIDI input'); });
    onDevices(names);
  };
  access.onstatechange = attach;
  attach();
}

// ---------------------------------------------------------------- demo loops
export interface DemoLoop { name: string; preset: string; pattern: SeqPattern; }

const n = (step: number, len: number, note: number, vel = 0.8) => ({ step, len, note, vel });
const chord = (step: number, len: number, notes: number[], vel = 0.7) => notes.map((x) => n(step, len, x, vel));

export const DEMO_LOOPS: DemoLoop[] = [
  {
    name: 'Bass / Reese', preset: 'Tube Reese Bass',
    pattern: { bpm: 124, steps: 32, notes: [
      n(0, 4, 40), n(4, 2, 40), n(6, 2, 43), n(8, 4, 45), n(12, 2, 43), n(14, 2, 38),
      n(16, 6, 40), n(22, 2, 47), n(24, 4, 45), n(28, 2, 43), n(30, 2, 42),
    ] },
  },
  {
    name: 'Pad', preset: 'Warm Saw Pad',
    pattern: { bpm: 84, steps: 64, notes: [
      ...chord(0, 15, [57, 60, 64, 67]), ...chord(16, 15, [53, 57, 60, 64]),
      ...chord(32, 15, [55, 60, 64, 67]), ...chord(48, 15, [55, 59, 62, 67]),
    ] },
  },
  {
    name: 'Lead', preset: 'Sync Lead',
    pattern: { bpm: 120, steps: 32, notes: [
      n(0, 3, 69), n(3, 1, 72), n(4, 2, 74), n(6, 2, 76), n(8, 4, 79), n(12, 2, 76), n(14, 2, 74),
      n(16, 3, 72), n(19, 1, 74), n(20, 2, 76), n(22, 2, 72), n(24, 6, 69), n(30, 2, 67),
    ] },
  },
];
