/**
 * Ruling W18: only a production build on a secure context gets the worker; a worker on the dev server would
 * serve stale pages.
 */
export function registerServiceWorker(): void {
  if (!import.meta.env.PROD || !window.isSecureContext || !('serviceWorker' in navigator)) return;
  // Without the worker the app still works, only not offline.
  navigator.serviceWorker.register('/sw.js').catch((error: unknown) => console.warn(error));
}

/** What `checkOfflineShell` found last. */
let shellCached = false;

/** The page itself and the scripts and styles it loaded: what a reload needs. */
function shellUrls(): string[] {
  const scripts = [...document.querySelectorAll<HTMLScriptElement>('script[type="module"][src]')].map((s) => s.src);
  const styles = [...document.querySelectorAll<HTMLLinkElement>('link[rel="stylesheet"][href]')].map((l) => l.href);
  return ['/index.html', ...scripts, ...styles];
}

/**
 * Looks whether the worker serves this page and its cache holds the page and its own scripts and styles; then
 * `opensWithoutServer` is true. The worker is in control from the second load but has kept the scripts only once they
 * went through it, so `controller` alone is not enough (review M8).
 */
export async function checkOfflineShell(): Promise<boolean> {
  const controlled = typeof navigator !== 'undefined' && Boolean(navigator.serviceWorker?.controller);
  if (!controlled || typeof caches === 'undefined') return (shellCached = false);
  try {
    const found = await Promise.all(shellUrls().map((url) => caches.match(url)));
    shellCached = found.every((response) => response !== undefined);
  } catch {
    shellCached = false;
  }
  return shellCached;
}

/**
 * Whether a reload without the server still opens the app: the worker serves this page and holds what it needs (as
 * `checkOfflineShell` found last). Never over plain HTTP (no worker there, F03).
 */
export function opensWithoutServer(): boolean {
  return shellCached && typeof navigator !== 'undefined' && Boolean(navigator.serviceWorker?.controller);
}
