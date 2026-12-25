/** How the pairing layer shows a code and the time it has left (ruling W32). */
/** How long a code lives: the server's `pairing::CODE_MS` (W43). */
export const CODE_MS = 600_000;

export function formatPairingCode(code: string): string {
  return `${code.slice(0, 3)} ${code.slice(3)}`;
}

/** Minutes and seconds, a started second counted whole: `0:00` only when nothing is left. */
export function formatCountdown(ms: number): string {
  const seconds = Math.max(0, Math.ceil(ms / 1000));
  return `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, '0')}`;
}
