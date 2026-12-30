/** A rest's length on screen: seconds as `m:ss`. */

export function formatRest(seconds: number): string {
  return `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, '0')}`;
}

/** Seconds of a typed rest: `m:ss`, or plain seconds; `null` when it is no such length. */
export function parseRest(text: string): number | null {
  const match = /^(?:(\d+):([0-5]\d)|(\d+))$/.exec(text.trim());
  if (match === null) return null;
  const [, minutes, seconds, plain] = match;
  return plain !== undefined ? Number(plain) : Number(minutes) * 60 + Number(seconds);
}
