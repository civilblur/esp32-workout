/** A new record's id: 128 random bits as 32 lowercase hex (W10). Works without a secure context. */
export function newId(): string {
  return Array.from(crypto.getRandomValues(new Uint8Array(16)), (byte) => byte.toString(16).padStart(2, '0')).join('');
}
