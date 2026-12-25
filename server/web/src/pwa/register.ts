/**
 * Ruling W18: only a production build on a secure context gets the worker; a worker on the dev server would
 * serve stale pages.
 */
export function registerServiceWorker(): void {
  if (!import.meta.env.PROD || !window.isSecureContext || !('serviceWorker' in navigator)) return;
  // Without the worker the app still works, only not offline.
  navigator.serviceWorker.register('/sw.js').catch((error: unknown) => console.warn(error));
}
