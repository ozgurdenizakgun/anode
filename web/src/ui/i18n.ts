// Turkish / English texts for both pages (this one and Anode Studio, which imports this file).
// The language is chosen once per page load: the saved choice, else the browser's language.
// Switching saves the choice and reloads, so no component has to re-render its texts.

export type Lang = 'tr' | 'en';

const KEY = 'anode-lang'; // shared by both sites (same origin)

function initial(): Lang {
  try {
    const saved = globalThis.localStorage?.getItem(KEY);
    if (saved === 'tr' || saved === 'en') return saved;
  } catch { /* storage blocked: fall through */ }
  return /^tr\b/i.test(globalThis.navigator?.language ?? 'en') ? 'tr' : 'en';
}

export const lang: Lang = initial();

/** The text in the current language. */
export const L = (tr: string, en: string): string => (lang === 'tr' ? tr : en);

/** Static HTML is written in Turkish; `data-en` (content), `data-en-title` and
    `data-en-aria-label` hold the English version. */
export function translateStatic(root: Document = document): void {
  root.documentElement.lang = lang;
  if (lang === 'tr') return;
  root.querySelectorAll<HTMLElement>('[data-en]').forEach((e) => { e.innerHTML = e.dataset.en!; });
  for (const attr of ['title', 'aria-label', 'content']) {
    root.querySelectorAll(`[data-en-${attr}]`).forEach((e) => e.setAttribute(attr, e.getAttribute(`data-en-${attr}`)!));
  }
}

/** Button that shows the other language and switches to it. `beforeSwitch` may save work first. */
export function langButton(beforeSwitch?: () => unknown): HTMLButtonElement {
  const other: Lang = lang === 'tr' ? 'en' : 'tr';
  const b = document.createElement('button');
  b.type = 'button';
  b.className = 'lang small';
  b.lang = other;
  b.textContent = other.toUpperCase();
  b.title = other === 'en' ? 'Switch to English' : 'Türkçeye geç';
  b.setAttribute('aria-label', b.title);
  b.addEventListener('click', async () => {
    await beforeSwitch?.();
    try { localStorage.setItem(KEY, other); } catch { /* the choice lasts only if storage works */ }
    location.reload();
  });
  return b;
}
