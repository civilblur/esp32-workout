/** The test's `WebSocket`: it connects nowhere, and a test plays the server's part. */
export class FakeSocket {
  /** Every one made since the test began, oldest first. */
  static made: FakeSocket[] = [];
  onopen: (() => void) | null = null;
  onmessage: ((event: { data: unknown }) => void) | null = null;
  onclose: ((event: { code: number }) => void) | null = null;
  /** The app closed it. */
  closed = false;

  constructor(readonly url: string) {
    FakeSocket.made.push(this);
  }

  static last(): FakeSocket {
    return FakeSocket.made.at(-1)!;
  }

  close(): void {
    this.closed = true;
  }

  open(): void {
    this.onopen?.();
  }

  /** A message of the server's: an object goes as its JSON text. */
  send(message: unknown): void {
    this.onmessage?.({ data: typeof message === 'string' ? message : JSON.stringify(message) });
  }

  /** The connection ends, by the server or the network. */
  drop(code = 1006): void {
    this.onclose?.({ code });
  }
}
