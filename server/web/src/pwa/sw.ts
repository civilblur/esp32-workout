// The service worker, built to /sw.js (ruling W18).
import { swStrategy } from './strategy';

declare const self: ServiceWorkerGlobalScope;

// vite.config.ts puts the build's hash here, so every build has its own cache and a changed sw.js.
const CACHE = 'sibyl-__BUILD_HASH__';

self.addEventListener('install', (event) => {
  event.waitUntil(caches.open(CACHE).then((cache) => cache.addAll(['/', '/index.html'])));
});

self.addEventListener('activate', (event) => {
  event.waitUntil(
    caches.keys().then((names) => Promise.all(names.filter((name) => name !== CACHE).map((name) => caches.delete(name)))),
  );
});

self.addEventListener('fetch', (event) => {
  const { request } = event;
  if (request.method !== 'GET') return;
  const strategy = swStrategy(new URL(request.url), request.mode, self.location.origin);
  if (strategy === 'cache-first') event.respondWith(cacheFirst(request));
  if (strategy === 'network-first') event.respondWith(networkFirst(request));
});

async function cacheFirst(request: Request): Promise<Response> {
  const cache = await caches.open(CACHE);
  const cached = await cache.match(request);
  if (cached) return cached;
  const response = await fetch(request);
  if (response.ok) await cache.put(request, response.clone());
  return response;
}

async function networkFirst(request: Request): Promise<Response> {
  try {
    return await fetch(request);
  } catch (error) {
    const cached = await (await caches.open(CACHE)).match('/index.html');
    if (cached) return cached;
    throw error;
  }
}
