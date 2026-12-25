/** The client for every route of `protocol/README.md` that the web app uses. Same origin, cookie session. */
import type {
  ChangesPage,
  DeviceRow,
  ExerciseListReply,
  ExerciseSeriesReply,
  MuscleGroupsReply,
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
  setup(b: { username: string; password: string; setup_token: string }): Promise<{ username: string }>;
  login(b: { username: string; password: string }): Promise<{ username: string }>;
  logout(): Promise<void>;
  me(): Promise<{ username: string }>;
  accounts(): Promise<string[]>;
  createAccount(b: { username: string; password: string }): Promise<void>;
  removeAccount(username: string): Promise<void>;
  changePassword(b: { current_password: string; new_password: string }): Promise<void>;
  devices(): Promise<DeviceRow[]>;
  revokeDevice(id: number): Promise<void>;
  /** The code pairs only while this session lives: logging out ends it (W42). */
  issuePairingCode(): Promise<{ code: string; expires_at_ms: number }>;
  changes(since: number, limit?: number): Promise<ChangesPage>;
  writeRecords(records: WebWrite[]): Promise<WriteReply>;
  trainingDays(q: StatsQuery): Promise<TrainingDaysReply>;
  muscleGroups(q: StatsQuery): Promise<MuscleGroupsReply>;
  exerciseList(q: StatsQuery): Promise<ExerciseListReply>;
  exerciseSeries(id: string, q: StatsQuery): Promise<ExerciseSeriesReply>;
}

type Method = 'GET' | 'POST' | 'DELETE';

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

export function createApiClient(options: ApiClientOptions = {}): ApiClient {
  const base = `${options.baseUrl ?? ''}/api/v1`;
  // Looked up per call, and never called as a method of `options` (a browser's `fetch` refuses that).
  const send: typeof fetch = options.fetch ?? ((input, init) => fetch(input, init));

  async function request<T>(method: Method, path: string, body?: unknown): Promise<T> {
    const init: RequestInit = { method, credentials: 'same-origin' };
    if (body !== undefined) {
      init.headers = { 'content-type': 'application/json' };
      init.body = JSON.stringify(body);
    }
    let response: Response;
    let text: string;
    try {
      response = await send(base + path, init);
      text = await response.text();
    } catch {
      throw new ApiError(0, 'offline', 'the server did not answer');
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

  const get = <T>(path: string) => request<T>('GET', path);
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
    issuePairingCode: () => post('/pairing-codes'),
    changes: (since, limit) => get(`/changes?since=${since}${limit === undefined ? '' : `&limit=${limit}`}`),
    writeRecords: (records) => post('/records', { records }),
    trainingDays: (q) => get(`/stats/training-days${statsQuery(q)}`),
    muscleGroups: (q) => get(`/stats/muscle-groups${statsQuery(q)}`),
    exerciseList: (q) => get(`/stats/exercises${statsQuery(q)}`),
    exerciseSeries: (id, q) => get(`/stats/exercises/${encodeURIComponent(id)}${statsQuery(q)}`),
  };
}
