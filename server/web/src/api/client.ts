/** The client for every route of `protocol/README.md` that the web app uses. Same origin, cookie session. */
import { noteServerTime } from '../model/serverClock';
import type {
  ChangesPage,
  DeviceRow,
  ExerciseListReply,
  ExerciseSeriesReply,
  McpTokenRow,
  MuscleGroupsReply,
  NewMcpToken,
  PictureReply,
  SessionReply,
  StatsQuery,
  TrainingDaysReply,
  WebWrite,
  WriteReply,
} from './types';

/**
 * The server's codes a page may tell apart, and two of the client's own: `offline` (no answer) and `bad_reply`
 * (an answer that is not the server's). `busy`: a password check waited too long; try again.
 */
export type ApiErrorCode =
  | 'offline'
  | 'bad_reply'
  | 'busy'
  | 'unauthorized'
  | 'bad_login'
  | 'bad_setup_token'
  | 'rate_limited'
  | 'already_set_up'
  | 'bad_username'
  | 'bad_password'
  | 'username_taken'
  | 'cannot_remove_self'
  | 'not_found'
  | 'stale'
  | 'invalid_record'
  | 'not_jpeg'
  | 'too_large'
  | 'bad_picture'
  | 'pictures_full'
  | 'bad_name'
  | 'too_many_tokens'
  | (string & {});

export class ApiError extends Error {
  constructor(
    /** The HTTP status; 0 when there was no answer. */
    readonly status: number,
    readonly code: ApiErrorCode,
    readonly detail: string,
    /** The record a refused write batch names, from 0. */
    readonly index?: number,
  ) {
    super(`${code}: ${detail}`);
    this.name = 'ApiError';
  }
}

export interface ApiClientOptions {
  baseUrl?: string;
  fetch?: typeof fetch;
  /** The session is missing or over, on any route: go to the login page. */
  onUnauthorized?: () => void;
}

export interface ApiClient {
  health(): Promise<{ ok: boolean; name: string; version: string }>;
  setupStatus(): Promise<{ needs_setup: boolean }>;
  setup(b: { username: string; password: string; setup_token: string }): Promise<SessionReply>;
  login(b: { username: string; password: string }): Promise<SessionReply>;
  logout(): Promise<void>;
  me(): Promise<SessionReply>;
  accounts(): Promise<string[]>;
  createAccount(b: { username: string; password: string }): Promise<void>;
  removeAccount(username: string): Promise<void>;
  changePassword(b: { current_password: string; new_password: string }): Promise<void>;
  devices(): Promise<DeviceRow[]>;
  revokeDevice(id: number): Promise<void>;
  mcpTokens(): Promise<McpTokenRow[]>;
  /** The reply holds the token: shown once, never stored by the web app. */
  createMcpToken(name: string): Promise<NewMcpToken>;
  removeMcpToken(id: number): Promise<void>;
  /** The code pairs only while this session lives: logging out ends it (W42). */
  issuePairingCode(): Promise<{ code: string; expires_at_ms: number }>;
  changes(since: number, limit?: number): Promise<ChangesPage>;
  writeRecords(records: WebWrite[]): Promise<WriteReply>;
  /** JPEG bytes, at most 256 KiB. The same bytes give the same id. */
  uploadPicture(jpeg: Blob): Promise<PictureReply>;
  trainingDays(q: StatsQuery): Promise<TrainingDaysReply>;
  muscleGroups(q: StatsQuery): Promise<MuscleGroupsReply>;
  exerciseList(q: StatsQuery): Promise<ExerciseListReply>;
  exerciseSeries(id: string, q: StatsQuery): Promise<ExerciseSeriesReply>;
}

export type Method = 'GET' | 'POST' | 'DELETE';

function parseJson(text: string): unknown {
  try {
    return JSON.parse(text) as unknown;
  } catch {
    return undefined;
  }
}

function toApiError(status: number, body: unknown): ApiError {
  if (typeof body === 'object' && body !== null && 'error' in body && typeof body.error === 'string') {
    const { detail, index } = body as { detail?: unknown; index?: unknown };
    return new ApiError(
      status,
      body.error,
      typeof detail === 'string' ? detail : '',
      typeof index === 'number' ? index : undefined,
    );
  }
  return new ApiError(status, 'bad_reply', 'not an answer of the server');
}

function statsQuery({ range, today }: StatsQuery): string {
  return `?${new URLSearchParams({ range, today }).toString()}`;
}

/** Where an uploaded picture is read (an exercise's `picture_upload`). */
export function pictureUrl(id: string): string {
  return `/api/v1/pictures/${encodeURIComponent(id)}`;
}

/** Every reply carries the server's time; one from something in between (a proxy) does not. */
function noteReplyTime(response: Response, sentAt: number): void {
  // An empty one is no time: `Number` would read it as 0.
  const header = response.headers.get('x-server-time-ms')?.trim();
  const serverMs = header ? Number(header) : NaN;
  if (Number.isFinite(serverMs)) noteServerTime(serverMs, sentAt, Date.now());
}

/**
 * The records and the stats get no longer than this for an answer: a server whose address can't be reached (the phone
 * on another network) leaves a request hanging until the system gives up, a minute or two. Without an answer by then
 * it is offline, so the banner says so and an editor's SAVE says "Not saved: offline" instead of spinning.
 */
export const REPLY_TIMEOUT_MS = 8_000;

/** A request to the server's API: JSON in and out, its errors as `ApiError`s. `timeoutMs`: offline past it. */
export type ApiRequest = <T>(method: Method, path: string, body?: unknown, timeoutMs?: number) => Promise<T>;

/** Sends to `/api/v1` with the session cookie; a 401 `unauthorized` calls `onUnauthorized`. */
export function createApiRequest(options: ApiClientOptions = {}): {
  request: ApiRequest;
  exchange: <T>(
    method: Method,
    path: string,
    content: Pick<RequestInit, 'headers' | 'body'>,
    timeoutMs?: number,
  ) => Promise<T>;
} {
  const base = `${options.baseUrl ?? ''}/api/v1`;
  // Looked up per call, and never called as a method of `options` (a browser's `fetch` refuses that).
  const send: typeof fetch = options.fetch ?? ((input, init) => fetch(input, init));

  async function exchange<T>(
    method: Method,
    path: string,
    content: Pick<RequestInit, 'headers' | 'body'>,
    timeoutMs?: number,
  ): Promise<T> {
    const abort = timeoutMs === undefined ? undefined : new AbortController();
    const init: RequestInit = { method, credentials: 'same-origin', ...content, signal: abort?.signal };
    const timer = abort && setTimeout(() => abort.abort(), timeoutMs);
    let response: Response;
    let text: string;
    try {
      const sentAt = Date.now();
      response = await send(base + path, init);
      noteReplyTime(response, sentAt);
      text = await response.text();
    } catch {
      throw new ApiError(0, 'offline', 'the server did not answer');
    } finally {
      clearTimeout(timer);
    }
    const reply = text === '' ? undefined : parseJson(text);
    if (!response.ok) {
      const error = toApiError(response.status, reply);
      if (error.status === 401 && error.code === 'unauthorized') options.onUnauthorized?.();
      throw error;
    }
    if (text !== '' && reply === undefined) throw toApiError(response.status, reply);
    return reply as T;
  }

  const request: ApiRequest = <T>(method: Method, path: string, body?: unknown, timeoutMs?: number) =>
    exchange<T>(
      method,
      path,
      body === undefined ? {} : { headers: { 'content-type': 'application/json' }, body: JSON.stringify(body) },
      timeoutMs,
    );

  return { request, exchange };
}

export function createApiClient(options: ApiClientOptions = {}): ApiClient {
  const { request, exchange } = createApiRequest(options);

  const get = <T>(path: string) => request<T>('GET', path);
  /** The records and the stats: offline once `REPLY_TIMEOUT_MS` passes without an answer. */
  const timed = <T>(path: string, body?: unknown) =>
    request<T>(body === undefined ? 'GET' : 'POST', path, body, REPLY_TIMEOUT_MS);
  const post = <T>(path: string, body?: unknown) => request<T>('POST', path, body);
  const remove = (path: string) => request<void>('DELETE', path);

  return {
    health: () => get('/health'),
    setupStatus: () => get('/setup'),
    setup: (b) => post('/setup', b),
    login: (b) => post('/login', b),
    logout: () => post('/logout'),
    me: () => get('/me'),
    accounts: async () => (await get<{ accounts: string[] }>('/accounts')).accounts,
    createAccount: async (b) => {
      await post('/accounts', b);
    },
    removeAccount: (username) => remove(`/accounts/${encodeURIComponent(username)}`),
    changePassword: (b) => post('/password', b),
    devices: async () => (await get<{ devices: DeviceRow[] }>('/devices')).devices,
    revokeDevice: (id) => remove(`/devices/${id}`),
    mcpTokens: async () => (await get<{ tokens: McpTokenRow[] }>('/mcp-tokens')).tokens,
    createMcpToken: (name) => post('/mcp-tokens', { name }),
    removeMcpToken: (id) => remove(`/mcp-tokens/${id}`),
    issuePairingCode: () => post('/pairing-codes'),
    changes: (since, limit) => timed(`/changes?since=${since}${limit === undefined ? '' : `&limit=${limit}`}`),
    writeRecords: (records) => timed('/records', { records }),
    uploadPicture: (jpeg) => exchange('POST', '/pictures', { headers: { 'content-type': 'image/jpeg' }, body: jpeg }),
    trainingDays: (q) => timed(`/stats/training-days${statsQuery(q)}`),
    muscleGroups: (q) => timed(`/stats/muscle-groups${statsQuery(q)}`),
    exerciseList: (q) => timed(`/stats/exercises${statsQuery(q)}`),
    exerciseSeries: (id, q) => timed(`/stats/exercises/${encodeURIComponent(id)}${statsQuery(q)}`),
  };
}
