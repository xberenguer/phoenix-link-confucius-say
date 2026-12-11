const PREFIX = 'phoenix-cpp-demo:' + self.registration.scope + ':';
const CACHE = PREFIX + "ee1d060aaac78a047ac3";
const FILES = ["./", "./BUNDLE_MANIFEST.json", "./PROVENANCE.json", "./THIRD_PARTY_LICENSES.txt", "./app.js", "./background-clock.js", "./control-config.js", "./index.html", "./phoenix.data", "./phoenix.js", "./phoenix.wasm", "./source-config.js", "./style.css"];
self.addEventListener('install', event => {
  event.waitUntil((async () => {
    try {
      const cache = await caches.open(CACHE);
      await cache.addAll(FILES.map(file => new Request(new URL(file, self.registration.scope), { cache: 'reload' })));
      await self.skipWaiting();
    } catch (error) {
      await caches.delete(CACHE);
      throw error;
    }
  })());
});
self.addEventListener('activate', event => {
  event.waitUntil((async () => {
    const old = (await caches.keys()).filter(key => key.startsWith(PREFIX) && key !== CACHE);
    await Promise.all(old.map(key => caches.delete(key)));
    await self.clients.claim();
    if (old.length) {
      const windows = await self.clients.matchAll({ type: 'window' });
      for (const client of windows) {
        if (client.url.startsWith(self.registration.scope)) {
          // Starting navigation without awaiting it lets activation finish;
          // navigation fetches are held until this event has settled.
          client.navigate(client.url).catch(() => {});
        }
      }
    }
  })());
});
self.addEventListener('fetch', event => {
  if (event.request.method === 'GET' && event.request.url.startsWith(self.registration.scope)) {
    event.respondWith((async () => {
      const cache = await caches.open(CACHE);
      return (await cache.match(event.request)) || fetch(event.request);
    })());
  }
});
