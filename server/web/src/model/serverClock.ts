/**
 * The server's time (GLOSSARY "Server time") as this browser can tell it: what the session page writes and counts
 * with, however wrong the browser's own clock is. Times are whole Unix milliseconds.
 */

const KEPT = 5;

/** The last offsets measured, oldest first: server time minus this browser's clock. */
let samples: number[] = [];
/** An offset kept from an earlier visit; it counts only until a sample comes. */
let restored: number | null = null;

/** A reply said `serverMs`; its request left at `sentAt` and it arrived at `receivedAt`, both by this browser. */
export function noteServerTime(serverMs: number, sentAt: number, receivedAt: number): void {
  // The server wrote its time as the reply left: half the round trip before it arrived.
  const offset = serverMs + (receivedAt - sentAt) / 2 - receivedAt;
  samples = [...samples, offset].slice(-KEPT);
}

/** The median of the samples, so one slow reply moves nothing; `null` before any is known. */
export function serverOffset(): number | null {
  if (samples.length === 0) return restored;
  const sorted = [...samples].sort((a, b) => a - b);
  const middle = (sorted.length - 1) / 2;
  return Math.round((sorted[Math.floor(middle)]! + sorted[Math.ceil(middle)]!) / 2);
}

export function serverNow(): number {
  return Date.now() + (serverOffset() ?? 0);
}

export function restoreServerOffset(ms: number): void {
  restored = ms;
}

export function resetServerClockForTest(): void {
  samples = [];
  restored = null;
}
