// Offline use: registers the service worker that the build writes (web/offline-plugin.ts). After one
// visit the page works without a network and can be installed as an app from the browser's menu.

/** `canReload` says whether nothing would be lost by a reload (the start screen is still showing).
    Then a waiting new version takes over at once; otherwise it does on the next visit. */
export function registerOffline(canReload: () => boolean): void {
  if (!import.meta.env.PROD || !('serviceWorker' in navigator)) return;
  const hadController = navigator.serviceWorker.controller !== null;
  let reloading = false;
  navigator.serviceWorker.addEventListener('controllerchange', () => {
    if (hadController && !reloading && canReload()) { reloading = true; location.reload(); }
  });
  void navigator.serviceWorker.register(new URL('sw.js', document.baseURI)).then((reg) => {
    const activate = (w: ServiceWorker | null) => { if (w !== null && hadController && canReload()) w.postMessage('activate'); };
    activate(reg.waiting);
    reg.addEventListener('updatefound', () => {
      const w = reg.installing;
      w?.addEventListener('statechange', () => { if (w.state === 'installed') activate(w); });
    });
  }).catch(() => undefined); // offline support is optional: the page works without it
}
