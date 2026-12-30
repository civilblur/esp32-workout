/** The wire shapes of `protocol/README.md`, `snake_case` as on the wire. */

export interface WireRecord {
  id: string;
  kind: string;
  changed_at_ms: number;
  approx: boolean;
  writer: string;
  hidden: boolean;
  data: Record<string, unknown>;
}

export interface PulledRecord extends WireRecord {
  change_no: number;
}

export interface ChangesPage {
  records: PulledRecord[];
  next: number;
  more: boolean;
  db_id: string;
}

/** What `/setup`, `/login` and `/me` answer. */
export interface SessionReply {
  username: string;
  /** When the session ends; a server from before this gives none. */
  expires_at_ms?: number;
}

export interface WebWrite {
  id: string;
  kind: string;
  hidden: boolean;
  data: Record<string, unknown>;
  base_change_no: number;
}

export interface WriteReply {
  records: PulledRecord[];
  db_id: string;
}

export interface DeviceRow {
  id: number;
  name: string;
  created_at_ms: number;
  last_seen_ms: number | null;
  revoked: boolean;
}

/** A live MCP token as Settings lists it (`GET /api/v1/mcp-tokens`); never the token itself. */
export interface McpTokenRow {
  id: number;
  name: string;
  /** The user name of the account that made it. */
  created_by: string;
  created_at_ms: number;
  last_used_ms: number | null;
}

/** A token just made (`POST /api/v1/mcp-tokens`): the only time its text is known. */
export interface NewMcpToken {
  id: number;
  name: string;
  token: string;
  created_at_ms: number;
}

export type StatsRange = '4w' | '12w' | '6m' | '1y' | 'all';

export interface StatsQuery {
  range: StatsRange;
  today: string;
}

export interface TrainingDaysReply {
  range: StatsRange;
  target: number;
  weeks: { start: string; count: number; fulfilled: boolean; days: string[] }[];
}

export interface MuscleGroupsReply {
  range: StatsRange;
  weeks: {
    start: string;
    groups: Partial<Record<string, { main: number; helping: number; volume_g: number }>>;
  }[];
}

export interface ExerciseListReply {
  range: StatsRange;
  exercises: {
    exercise_id: string;
    name: string;
    sessions: number;
    last: { day: string; weight_g: number; reps: number } | null;
  }[];
}

export interface ExerciseSeriesReply {
  exercise_id: string;
  name: string;
  range: StatsRange;
  sessions: number;
  bucket: 'session' | 'month';
  points: {
    day: string;
    weight_g: number;
    reps: number;
    volume_g: number;
    best: boolean;
    session_id: string | null;
  }[];
}

export interface PictureReply {
  picture_id: string;
}

/** GLOSSARY "Home Assistant status". */
export type HaStatus = 'logged_out' | 'connecting' | 'connected' | 'unreachable';

/** `GET /api/v1/ha`: the server's own Home Assistant login (GLOSSARY "Web Home Assistant login"). */
export interface HaStatusReply {
  status: HaStatus;
  /** The session's, else the env login's, else `null`. */
  url: string | null;
  username: string | null;
  /** The login in use is the env login (from the server's settings): no LOG OUT; a web login can take its place. */
  from_env: boolean;
  /** The server's settings hold a login: LOG OUT of a web login goes back to it. */
  env_login: boolean;
  /** That login's user (`null` without one): the one LOG OUT of a web login goes back to. */
  env_username: string | null;
  /** That login was refused for a reason only the server's settings fix: LOG OUT of a web login leaves it logged out. */
  env_login_blocked: boolean;
  /** Why the env login failed: an error code of the login, or `two_factor`. */
  env_error: string | null;
}

/** `POST /api/v1/ha/login` and `/ha/login/code`. */
export interface HaLoginReply {
  result: 'logged_in' | 'two_factor';
}

/** `POST /api/v1/ha/retry` (TRY AGAIN): an attempt started, one was already on its way, or nothing to try. */
export interface HaRetryReply {
  result: 'tried' | 'running' | 'nothing';
}

/** What `GET /api/v1/ha/options` lists. */
export type HaOptionKind = 'media_player' | 'light' | 'presence' | 'action' | 'notify';

/**
 * `POST /api/v1/ha/rest-alarm-test`: the Alarm speakers (one or more, the media player while none is chosen), the
 * sound (not `off`) and how long it rings (1–30 s).
 */
export interface HaRestAlarmTest {
  entity_ids: string[];
  sound: string;
  seconds: number;
}

/** `POST /api/v1/ha/rest-alarm-test/stop` (GLOSSARY "Stop test"): the speakers the test plays on. */
export interface HaRestAlarmStop {
  entity_ids: string[];
}

/** One entity of a picker's list: `name` is its friendly name, else its id; `state` is `null` for a notify action. */
export interface HaOption {
  entity_id: string;
  name: string;
  state: string | null;
}

export interface HaOptionsReply {
  options: HaOption[];
  /** When the server fetched the list from Home Assistant (Unix ms). */
  fetched_at_ms: number;
}

/** `POST /api/v1/ha/actions`: a media command or a trigger button, nothing else. */
export type HaAction =
  | { action: 'media'; entity_id: string; command: 'play_pause' | 'next' | 'previous' }
  | { action: 'media'; entity_id: string; command: 'volume'; volume_pct: number }
  | { action: 'trigger'; entity_id: string };
