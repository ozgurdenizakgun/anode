import { defineConfig } from 'vite';

// Relative base: the site is served from a sub-path (https://<user>.github.io/anode/), so every
// URL in the build must be relative. The AudioWorklet and the import Worker are separate chunks;
// anode.wasm / studio.wasm are copied from public/ and fetched relative to the page.
// Two entry points: index.html (Anode, single synth) and studio.html (Anode Studio).
export default defineConfig({
  base: './',
  build: {
    outDir: 'dist',
    target: 'es2022',
    assetsInlineLimit: 0, // never inline the worklet / worker as data: URLs
    sourcemap: false,
    rollupOptions: {
      input: {
        main: 'index.html',
        studio: 'studio.html',
      },
    },
  },
  worker: {
    format: 'es',
  },
});
