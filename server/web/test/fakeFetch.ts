/** A `fetch` for tests: records every call and answers the scripted replies in order. */
export interface FakeCall {
  url: string;
  method: string;
  headers: Record<string, string>;
  credentials: RequestInit['credentials'];
  /** A JSON body parsed, any other body as sent; `undefined` when none was sent. */
  body: unknown;
}

/** A status with optional headers and a JSON or ready text body, or an `Error` the call rejects with. */
export type FakeReply = { status?: number; json?: unknown; text?: string; headers?: Record<string, string> } | Error;

export interface FakeFetch {
  fetch: typeof fetch;
  calls: FakeCall[];
}

export function fakeFetch(...replies: FakeReply[]): FakeFetch {
  const calls: FakeCall[] = [];
  const fake = async (input: Parameters<typeof fetch>[0], init: RequestInit = {}): Promise<Response> => {
    calls.push({
      url: String(input),
      method: init.method ?? 'GET',
      headers: Object.fromEntries(new Headers(init.headers)),
      credentials: init.credentials,
      body: typeof init.body === 'string' ? (JSON.parse(init.body) as unknown) : (init.body ?? undefined),
    });
    const reply = replies.shift();
    if (reply === undefined) throw new Error(`no scripted reply for ${String(input)}`);
    if (reply instanceof Error) throw reply;
    const body = reply.text ?? (reply.json === undefined ? null : JSON.stringify(reply.json));
    return new Response(body, { status: reply.status ?? 200, headers: reply.headers });
  };
  return { fetch: fake, calls };
}
