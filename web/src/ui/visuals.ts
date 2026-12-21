// Canvas views: a perspective stack of the 64 wavetable frames, and a triggered oscilloscope.

import { L } from './i18n';

const ORANGE = '#FF7A2F', CYAN = '#38BDF8', PANEL = '#171B21';

function fitCanvas(c: HTMLCanvasElement): CanvasRenderingContext2D {
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const w = Math.max(1, Math.round(c.clientWidth * dpr)), h = Math.max(1, Math.round(c.clientHeight * dpr));
  if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
  const g = c.getContext('2d')!;
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  return g;
}

export class WavetableView {
  private data: Float32Array | null = null;
  private frames = 0;
  private points = 0;
  private live = -1;
  private liveTarget = -1;
  private dirty = true;
  private label = '';

  constructor(private readonly canvas: HTMLCanvasElement) {
    new ResizeObserver(() => { this.dirty = true; }).observe(canvas);
  }

  setTable(data: Float32Array | null, frames: number, points: number, label: string): void {
    this.data = data; this.frames = frames; this.points = points; this.label = label; this.dirty = true;
  }

  /** Live frame position of the newest voice (0 ... 63), or < 0 when idle. */
  setLiveFrame(f: number): void { this.liveTarget = f; }

  draw(): void {
    // ease the highlighted frame towards the engine's value between ~40 Hz updates
    const t = this.liveTarget;
    const next = t < 0 ? -1 : this.live < 0 ? t : this.live + (t - this.live) * 0.35;
    if (Math.abs(next - this.live) > 0.01 || (next < 0) !== (this.live < 0)) { this.live = next; this.dirty = true; }
    if (!this.dirty) return;
    this.dirty = false;

    const c = this.canvas, g = fitCanvas(c);
    const W = c.clientWidth, H = c.clientHeight;
    g.clearRect(0, 0, W, H);
    g.fillStyle = PANEL;
    g.fillRect(0, 0, W, H);
    const d = this.data;
    if (d === null || this.frames === 0) {
      g.fillStyle = '#6B7280';
      g.font = '12px system-ui, sans-serif';
      g.fillText(L('Tablo hazırlanıyor…', 'Preparing the table…'), 12, 20);
      return;
    }
    const n = this.frames, pts = this.points;
    const depthX = W * 0.24, depthY = H * 0.42;
    const baseW = W * 0.68, amp = H * 0.16;
    const x0 = W * 0.05, y0 = H * 0.78;
    // back to front: each frame paints over the ones behind it
    for (let f = n - 1; f >= 0; f--) {
      const k = f / (n - 1);
      const ox = x0 + k * depthX, oy = y0 - k * depthY;
      g.beginPath();
      for (let i = 0; i <= pts; i++) {
        const s = d[f * pts + (i % pts)];
        const x = ox + (i / pts) * baseW, y = oy - s * amp;
        if (i === 0) g.moveTo(x, y); else g.lineTo(x, y);
      }
      g.lineTo(ox + baseW, oy + amp * 1.05);
      g.lineTo(ox, oy + amp * 1.05);
      g.closePath();
      g.fillStyle = PANEL;
      g.fill();
      g.beginPath();
      for (let i = 0; i <= pts; i++) {
        const s = d[f * pts + (i % pts)];
        const x = ox + (i / pts) * baseW, y = oy - s * amp;
        if (i === 0) g.moveTo(x, y); else g.lineTo(x, y);
      }
      const shade = 0.25 + 0.55 * (1 - k);
      g.strokeStyle = `rgba(56, 189, 248, ${shade.toFixed(3)})`;
      g.lineWidth = 1;
      g.stroke();
    }
    if (this.live >= 0) {
      const f = Math.min(n - 1, Math.max(0, Math.round(this.live)));
      const k = f / (n - 1), ox = x0 + k * depthX, oy = y0 - k * depthY;
      g.beginPath();
      for (let i = 0; i <= pts; i++) {
        const s = d[f * pts + (i % pts)];
        const x = ox + (i / pts) * baseW, y = oy - s * amp;
        if (i === 0) g.moveTo(x, y); else g.lineTo(x, y);
      }
      g.strokeStyle = ORANGE;
      g.lineWidth = 2;
      g.stroke();
    }
    g.fillStyle = '#9CA3AF';
    g.font = '12px system-ui, sans-serif';
    g.fillText(this.label, 12, 18);
    if (this.live >= 0) {
      g.fillStyle = ORANGE;
      g.fillText(`frame ${Math.round(this.live) + 1}/${n}`, 12, 34);
    }
  }
}

export class Scope {
  private readonly buf: Float32Array;
  private fresh = false;

  constructor(private readonly canvas: HTMLCanvasElement, size: number) {
    this.buf = new Float32Array(size);
  }

  push(samples: Float32Array): void { this.buf.set(samples); this.fresh = true; }

  draw(): void {
    if (!this.fresh) return;
    this.fresh = false;
    const c = this.canvas, g = fitCanvas(c);
    const W = c.clientWidth, H = c.clientHeight;
    g.fillStyle = PANEL;
    g.fillRect(0, 0, W, H);
    g.strokeStyle = '#262C36';
    g.lineWidth = 1;
    g.beginPath(); g.moveTo(0, H / 2); g.lineTo(W, H / 2); g.stroke();

    const b = this.buf, show = Math.floor(b.length / 2);
    // trigger: first rising zero crossing in the first half, so the trace stands still
    let start = 0;
    for (let i = 1; i < b.length - show; i++) if (b[i - 1] < 0 && b[i] >= 0) { start = i; break; }
    let peak = 0;
    for (let i = 0; i < b.length; i++) peak = Math.max(peak, Math.abs(b[i]));
    g.beginPath();
    for (let i = 0; i < show; i++) {
      const x = (i / (show - 1)) * W, y = H / 2 - b[start + i] * H * 0.45;
      if (i === 0) g.moveTo(x, y); else g.lineTo(x, y);
    }
    g.strokeStyle = CYAN;
    g.lineWidth = 1.5;
    g.stroke();
    g.fillStyle = '#9CA3AF';
    g.font = '12px system-ui, sans-serif';
    g.fillText(`peak ${peak > 1e-6 ? (20 * Math.log10(peak)).toFixed(1) : '< -120'} dBFS`, 12, 18);
  }
}
