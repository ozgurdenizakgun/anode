import { expect, test, type Page } from '@playwright/test';

async function start(page: Page): Promise<string[]> {
  const errors: string[] = [];
  page.on('pageerror', (e) => errors.push(String(e)));
  page.on('console', (m) => { if (m.type() === 'error') errors.push(m.text()); });
  await page.addInitScript(() => {
    // listens in on whatever the page connects to the speakers
    const w = window as unknown as { __analysers: AnalyserNode[] };
    w.__analysers = [];
    const connect = AudioNode.prototype.connect as (this: AudioNode, ...a: unknown[]) => AudioNode;
    AudioNode.prototype.connect = function (this: AudioNode, ...a: unknown[]) {
      if (a[0] instanceof AudioDestinationNode) { const an = this.context.createAnalyser(); w.__analysers.push(an); connect.call(this, an); }
      return connect.apply(this, a);
    } as typeof AudioNode.prototype.connect;
  });
  await page.goto('./');
  await enter(page);
  return errors;
}

async function enter(page: Page): Promise<void> {
  await page.locator('#start').click();
  await expect(page.locator('#app')).toBeVisible({ timeout: 60_000 });
}

const peak = (page: Page, ms: number) => page.evaluate(async (time) => {
  const list = (window as unknown as { __analysers: AnalyserNode[] }).__analysers, b = new Float32Array(2048);
  let p = 0;
  const end = performance.now() + time;
  while (performance.now() < end) {
    for (const a of list) { a.getFloatTimeDomainData(b); for (const v of b) p = Math.max(p, Math.abs(v)); }
    await new Promise((r) => setTimeout(r, 10));
  }
  return p;
}, ms);

test('starts, the piano plays, nothing scrolls sideways', async ({ page }) => {
  const errors = await start(page);
  const extra = await page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth);
  expect(extra).toBeLessThanOrEqual(1);
  const key = page.locator('#piano-slot .key.white').nth(4);
  await key.scrollIntoViewIfNeeded();
  const box = (await key.boundingBox())!;
  await page.mouse.move(box.x + box.width / 2, box.y + box.height * 0.85);
  await page.mouse.down();
  expect(await peak(page, 800)).toBeGreaterThan(0.005);
  await expect(page.locator('#voices-active')).toHaveText('1');
  await page.mouse.up();
  await expect(page.locator('#voices-active')).toHaveText('0', { timeout: 15_000 });
  expect(errors).toEqual([]);
});

test('every parameter has a control; presets and demo loops work', async ({ page }) => {
  const errors = await start(page);
  // 94 parameters; "Voices" is the menu in the header
  expect(await page.locator('#modules, #voice-slot').locator('.knob, .toggle, .segmented, .select, .hslider').count()).toBe(93);
  const preset = page.locator('#preset-slot select'), before = await preset.inputValue();
  await page.locator('#preset-next').click();
  await expect(preset).not.toHaveValue(before);
  await page.locator('#loops button').first().click();
  expect(await peak(page, 1500)).toBeGreaterThan(0.01);
  await page.locator('#panic').click();
  expect(errors).toEqual([]);
});

test('an instrument preset brings its wavetable; of quick changes the last one wins', async ({ page }) => {
  const errors = await start(page);
  const preset = page.locator('#preset-slot select'), table = page.locator('[data-osc="0"] select').first();
  await preset.selectOption({ label: 'Grand Piano' });
  await preset.selectOption({ label: 'Solo Violin' });
  await expect(table.locator('option:checked')).toHaveText('Violin');
  await page.waitForTimeout(500);
  await expect(preset.locator('option:checked')).toHaveText('Solo Violin');
  await expect(table.locator('option:checked')).toHaveText('Violin');
  const key = page.locator('#piano-slot .key.white').nth(4);
  await key.scrollIntoViewIfNeeded();
  const box = (await key.boundingBox())!;
  await page.mouse.move(box.x + box.width / 2, box.y + box.height * 0.85);
  await page.mouse.down();
  expect(await peak(page, 800)).toBeGreaterThan(0.005);
  await page.mouse.up();
  await preset.selectOption({ label: 'Init' });
  await expect(table.locator('option:checked')).not.toHaveText('Violin');
  expect(errors).toEqual([]);
});

test('a .wav becomes a wavetable', async ({ page }) => {
  const errors = await start(page), n = 4096, b = Buffer.alloc(44 + 2 * n);
  b.write('RIFF', 0); b.writeUInt32LE(36 + 2 * n, 4); b.write('WAVEfmt ', 8); b.writeUInt32LE(16, 16);
  b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22); b.writeUInt32LE(48000, 24); b.writeUInt32LE(96000, 28); b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34);
  b.write('data', 36); b.writeUInt32LE(2 * n, 40);
  for (let i = 0; i < n; i++) b.writeInt16LE(Math.round(20000 * Math.sin((2 * Math.PI * i) / 2048)), 44 + 2 * i);
  const chooser = page.waitForEvent('filechooser');
  await page.locator('[data-osc="0"]').getByRole('button', { name: 'WAV…' }).click();
  await (await chooser).setFiles({ name: 'cycle.wav', mimeType: 'audio/wav', buffer: b });
  await expect(page.locator('[data-osc="0"] select').first()).toContainText('cycle', { timeout: 30_000 });
  expect(errors).toEqual([]);
});

test('Turkish and English', async ({ page }) => {
  await start(page);
  await expect(page.locator('html')).toHaveAttribute('lang', 'en');
  await page.locator('#lang-slot button').click();
  await expect(page.locator('#start')).toHaveText('Ses Motorunu Başlat');
  await enter(page);
  await expect(page.locator('html')).toHaveAttribute('lang', 'tr');
});

test('works offline after one visit', async ({ page, context, browserName }) => {
  test.skip(browserName !== 'chromium', 'Playwright emulates "offline" for service workers only in Chromium');
  await page.goto('./');
  await page.evaluate(async () => { await navigator.serviceWorker.ready; });
  await page.reload();
  await expect.poll(() => page.evaluate(() => navigator.serviceWorker.controller !== null)).toBe(true);
  await context.setOffline(true);
  expect(await start(page)).toEqual([]);
});
