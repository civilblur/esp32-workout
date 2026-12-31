/**
 * The changes channel (`protocol/README.md`, "Changes channel"): a WebSocket on which the server only says "changes up
 * to N exist", and, on a web stream, how its Home Assistant connection stands and what the watched media player does.
 * The browser sends the session cookie with the upgrade; the client sends nothing.
 */
import type { LiveState } from '../model/session';
import type { HaStatus } from './types';

export interface ChangesMessage {
  changeNo: number;
  serverTimeMs: number;
}

/** A web stream's Home Assistant frames: the connection (`ha_status`) and each watched entity (`ha_state`). */
export type HaMessage =
  | { type: 'ha_status'; status: HaStatus }
  | {
      type: 'ha_state';
      entityId: string;
      state: string;
      /** Only `media_title`, `media_artist`, `media_duration`, `media_position`, `media_position_updated_at` and
       * `volume_level`, as Home Assistant gave them. */
      attributes: Record<string, unknown>;
    };

const HA_STATUSES: readonly HaStatus[] = ['logged_out', 'connecting', 'connected', 'unreachable'];

export interface ChangesStreamOptions {
  /** A Home Assistant frame (web streams only). */
  onHa?: (message: HaMessage) => void;
  /**
   * True once a connection is open, false when it ends. `ended`: it ended or failed to open by itself (not closed by
   * the client to open it anew, nor by the server for a session that is over).
   */
  onLive?: (live: boolean, ended?: boolean) => void;
  /** The server closed it because the session is over (4401). No further try is made. */
  onSessionEnded?: () => void;
  /** A `live` message (GLOSSARY "Live session state"): the server's decision, as it stands. */
  onLiveState?: (state: LiveState) => void;
}

/** The waits before the tries; the last one repeats. */
const RETRY_MS = [1_000, 2_000, 4_000, 8_000, 16_000, 30_000];
const CLOSE_UNAUTHORIZED = 4401;

type Parsed =
  | { type: 'changes'; message: ChangesMessage }
  | { type: 'ha'; message: HaMessage }
  | { type: 'live'; message: LiveState };

const isNumber = (value: unknown): value is number => typeof value === 'number' && Number.isFinite(value);
const isText = (value: unknown): value is string => typeof value === 'string';
const isObject = (value: unknown): value is Record<string, unknown> =>
  typeof value === 'object' && value !== null && !Array.isArray(value);

/** A `live` message's `session`, camel-cased; `undefined` when malformed. */
function parseLiveSession(value: unknown): LiveState['session'] | undefined {
  if (value === null) return null;
  if (!isObject(value)) return undefined;
  const { id, twins, routine_id, variant, started_at_ms, ends_at_ms, last_set, rest, next } = value;
  if (!isText(id) || !Array.isArray(twins) || !twins.every(isText)) return undefined;
  if (!(routine_id === null || isText(routine_id)) || !(variant === null || isNumber(variant))) return undefined;
  if (!isNumber(started_at_ms) || !isNumber(ends_at_ms) || !isObject(last_set)) return undefined;
  if (!isText(last_set.id) || !isText(last_set.exercise_id) || !isNumber(last_set.logged_at_ms)) return undefined;
  const isRest = isObject(rest) && isText(rest.set_id) && isNumber(rest.ends_at_ms) && isNumber(rest.total_ms);
  const isNext = isObject(next) && isText(next.exercise_id) && isNumber(next.set_no);
  if (!(rest === null || isRest) || !(next === null || isNext)) return undefined;
  return {
    id,
    twins,
    routineId: routine_id,
    variant,
    startedAtMs: started_at_ms,
    endsAtMs: ends_at_ms,
    lastSet: {
      id: last_set.id,
      exerciseId: last_set.exercise_id,
      loggedAtMs: last_set.logged_at_ms,
    },
    rest:
      rest === null
        ? null
        : {
            setId: rest.set_id as string,
            endsAtMs: rest.ends_at_ms as number,
            totalMs: rest.total_ms as number,
          },
    next:
      next === null
        ? null
        : {
            exerciseId: next.exercise_id as string,
            setNo: next.set_no as number,
          },
  };
}

/** The message, or `null` for anything this client does not know. */
function parse(data: unknown): Parsed | null {
  let message: unknown;
  try {
    message = JSON.parse(String(data));
  } catch {
    return null;
  }
  if (typeof message !== 'object' || message === null) return null;
  const fields = message as Record<string, unknown>;
  const { type } = fields;
  if (type === 'changes') {
    const { change_no, server_time_ms } = fields;
    if (typeof change_no !== 'number' || typeof server_time_ms !== 'number') return null;
    return {
      type: 'changes',
      message: { changeNo: change_no, serverTimeMs: server_time_ms },
    };
  }
  if (type === 'live') {
    const { db_id, change_no } = fields;
    const session = parseLiveSession(fields.session);
    if (!isText(db_id) || !isNumber(change_no) || session === undefined) return null;
    return {
      type: 'live',
      message: { dbId: db_id, changeNo: change_no, session },
    };
  }
  if (type === 'ha_status') {
    const status = HA_STATUSES.find((known) => known === fields.status);
    return status ? { type: 'ha', message: { type: 'ha_status', status } } : null;
  }
  if (type === 'ha_state') {
    const { entity_id, state, attributes } = fields;
    if (typeof entity_id !== 'string' || typeof state !== 'string') return null;
    if (typeof attributes !== 'object' || attributes === null || Array.isArray(attributes)) return null;
    return {
      type: 'ha',
      message: {
        type: 'ha_state',
        entityId: entity_id,
        state,
        attributes: attributes as Record<string, unknown>,
      },
    };
  }
  return null;
}

/** Closes the stream; `reopen` opens it anew at once, without waiting for the next try (the server is back). */
export type ChangesStream = (() => void) & { reopen: () => void };

/**
 * Keeps the channel open until the returned function is called. A connection can die unheard (a phone that slept or
 * changed network), so it is opened anew when the tab becomes visible again and when the browser is online again.
 */
export function openChangesStream(
  onChanges: (message: ChangesMessage) => void,
  { onLive, onSessionEnded, onHa, onLiveState }: ChangesStreamOptions = {},
): ChangesStream {
  const url = `${location.protocol === 'https:' ? 'wss:' : 'ws:'}//${location.host}/api/v1/stream?live=1`;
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
      const parsed = parse(event.data);
      if (parsed === null) return;
      tries = 0;
      if (parsed.type === 'changes') onChanges(parsed.message);
      else if (parsed.type === 'live') onLiveState?.(parsed.message);
      else onHa?.(parsed.message);
    };
    // A failed upgrade ends here too.
    socket.onclose = (event) => {
      onLive?.(false, event.code !== CLOSE_UNAUTHORIZED);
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

  const close = () => {
    document.removeEventListener('visibilitychange', onVisibility);
    window.removeEventListener('online', reopen);
    drop();
  };
  return Object.assign(close, { reopen });
}
