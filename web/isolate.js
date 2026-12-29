// Lets the page use shared memory on a host that cannot send the two headers it needs (GitHub Pages).
// one file: the page's part registers it and reloads once; the worker's part adds the two headers
if (typeof window === 'undefined') {
  self.addEventListener('install', () => self.skipWaiting());
  self.addEventListener('activate', e => e.waitUntil(self.clients.claim()));
  self.addEventListener('fetch', e => {
    if (e.request.cache === 'only-if-cached' && e.request.mode !== 'same-origin') return;
    e.respondWith(fetch(e.request).then(r => {
      if (r.status === 0) return r;
      const h = new Headers(r.headers);
      h.set('Cross-Origin-Opener-Policy', 'same-origin'); h.set('Cross-Origin-Embedder-Policy', 'require-corp');
      return new Response(r.body, { status: r.status, statusText: r.statusText, headers: h });
    }));
  });
} else if (!crossOriginIsolated && 'serviceWorker' in navigator) {
  // Loaded without the worker: the first visit, or a forced reload (Shift), which goes past it. Loaded again, it goes through it. Not twice running:
  // then the browser will not have it. The page starts nothing meanwhile (reloading)
  let last = 0;
  try { last = +sessionStorage.isolated || 0; } catch {}
  if (!navigator.serviceWorker.controller && Date.now() - last > 3000) {
    self.reloading = true;
    let done = false;
    const again = () => { if (done) return; done = true; try { sessionStorage.isolated = Date.now(); } catch {} location.reload(); };
    navigator.serviceWorker.register('isolate.js').then(() => navigator.serviceWorker.ready).then(again, again);
    setTimeout(again, 8000);
  }
}
