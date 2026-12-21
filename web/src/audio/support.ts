// Browser checks and AudioContext care shared by both pages.

import { L } from '../ui/i18n';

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
