import { defineConfig } from 'vite';

// Relative base: the site is served from a sub-path (https://<user>.github.io/anode/), so every
// URL in the build must be relative. The AudioWorklet and the import Worker are separate chunks;
// anode.wasm is copied from public/ and fetched relative to the page.
// public/studio.html is copied as is: it only redirects to Anode Studio's own site
// (github.com/ozgurdenizakgun/anode-studio).
export default defineConfig({
  base: './',
  build: {
    outDir: 'dist',
    target: 'es2022',
    assetsInlineLimit: 0, // never inline the worklet / worker as data: URLs
    sourcemap: false,
  },
  worker: {
    format: 'es',
  },
});
