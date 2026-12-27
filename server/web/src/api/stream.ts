/**
 * The changes channel (`protocol/README.md`, "Changes channel"): a WebSocket on which the server only says "changes up
 * to N exist". The browser sends the session cookie with the upgrade; the client sends nothing.
 */

export interface ChangesMessage {
  changeNo: number;
  serverTimeMs: number;
}

export interface ChangesStreamOptions {
  /** True once a connection is open, false when it ends. */
  onLive?: (live: boolean) => void;
  /** The server closed it because the session is over (4401). No further try is made. */
  onSessionEnded?: () => void;
}

/** The waits before the tries; the last one repeats. */
const RETRY_MS = [1_000, 2_000, 4_000, 8_000, 16_000, 30_000];
const CLOSE_UNAUTHORIZED = 4401;

/** The message, or `null` for anything but a `changes` one. */
function parseChanges(data: unknown): ChangesMessage | null {
  let message: unknown;
  try {
    message = JSON.parse(String(data));
  } catch {
    return null;
  }
  if (typeof message !== 'object' || message === null) return null;
  const { type, change_no, server_time_ms } = message as Record<string, unknown>;
  if (type !== 'changes' || typeof change_no !== 'number' || typeof server_time_ms !== 'number') return null;
  return { changeNo: change_no, serverTimeMs: server_time_ms };
}

/**
 * Keeps the channel open until the returned function is called. A connection can die unheard (a phone that slept or
 * changed network), so it is opened anew when the tab becomes visible again and when the browser is online again.
 */
export function openChangesStream(
  onChanges: (message: ChangesMessage) => void,
  { onLive, onSessionEnded }: ChangesStreamOptions = {},
): () => void {
  const url = `${location.protocol === 'https:' ? 'wss:' : 'ws:'}//${location.host}/api/v1/stream`;
  let socket: WebSocket;
  let retry: number | undefined;
  /** Tries since the last message: an open alone proves nothing. */
  let tries = 0;
  /** The server ended the session (4401). */
  let ended = false;

  const connect = () => {
    socket = new WebSocket(url);
    socket.onopen = () => onLive?.(true);
    socket.onmessage = (event) => {
      const message = parseChanges(event.data);
      if (message === null) return;
      tries = 0;
      onChanges(message);
    };
    // A failed upgrade ends here too.
    socket.onclose = (event) => {
      onLive?.(false);
      if (event.code === CLOSE_UNAUTHORIZED) {
        ended = true;
        return onSessionEnded?.();
      }
      retry = window.setTimeout(connect, RETRY_MS[Math.min(tries++, RETRY_MS.length - 1)]);
    };
  };
  /** Nothing is heard from the socket after this. */
  const drop = () => {
    window.clearTimeout(retry);
    socket.onopen = socket.onmessage = socket.onclose = null;
    socket.close();
  };
  const reopen = () => {
    if (ended) return;
    drop();
    onLive?.(false);
    connect();
  };
  const onVisibility = () => {
    if (document.visibilityState === 'visible') reopen();
  };
  connect();
  document.addEventListener('visibilitychange', onVisibility);
  window.addEventListener('online', reopen);

  return () => {
    document.removeEventListener('visibilitychange', onVisibility);
    window.removeEventListener('online', reopen);
    drop();
  };
}
