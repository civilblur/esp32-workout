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
