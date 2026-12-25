// How the service worker answers a GET (ruling W18). The worker is a classic script, so nothing outside src/pwa/
// may be imported here, and the page imports none of this.
export type SwStrategy = 'cache-first' | 'network-first' | 'network-only';

export function swStrategy(url: URL, mode: RequestMode, origin: string): SwStrategy {
  if (url.origin !== origin || url.pathname === '/api' || url.pathname.startsWith('/api/')) return 'network-only';
  if (url.pathname.startsWith('/assets/')) return 'cache-first';
  return mode === 'navigate' ? 'network-first' : 'network-only';
}
