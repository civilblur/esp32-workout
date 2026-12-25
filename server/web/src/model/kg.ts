/** Grams on the wire, kg on screen. */

/** As the device's `to_kg_text`: at most three decimals, no zeros at the end. */
export function formatKg(g: number): string {
  return String(g / 1000);
}

/** Grams of a typed kg with at most two decimals, point or comma; `null` when it is no such weight. */
export function parseKg(text: string): number | null {
  const match = /^(\d+)(?:[.,](\d{1,2}))?$/.exec(text.trim());
  if (match === null) return null;
  const grams = Number(match[1]) * 1000 + Number((match[2] ?? '').padEnd(3, '0'));
  return Number.isSafeInteger(grams) ? grams : null;
}
