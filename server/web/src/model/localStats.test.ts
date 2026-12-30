import { snapshotOf } from '../../test/snapshot';
import { localExerciseSeries, localTrainingDays } from './localStats';
import type { LoggedSet, Session } from './records';

const seed = snapshotOf();
const bench = seed.exercises.find((e) => e.name === 'Bench press')!;

/** One session a day from `first`, `count` of them, each with one bench set heavier every tenth day. */
function daily(first: string, count: number) {
  const sessions: Session[] = [];
  const sets: LoggedSet[] = [];
  for (let n = 0; n < count; n += 1) {
    const day = new Date(Date.parse(`${first}T00:00:00Z`) + n * 86_400_000).toISOString().slice(0, 10);
    sessions.push({ id: `s${n}`, routineId: null, variant: null, day, hidden: false, changeNo: n, changedAtMs: 0 } as Session);
    sets.push({
      id: `x${n}`,
      sessionId: `s${n}`,
      exerciseId: bench.id,
      setNo: 1,
      weightG: 40_000 + Math.floor(n / 10) * 2_500,
      reps: 5,
      loggedAtMs: Date.parse(`${day}T10:00:00Z`),
      hidden: false,
      corrects: null,
      changeNo: n,
      changedAtMs: 0,
    } as LoggedSet);
  }
  return snapshotOf({ sessions, sets });
}

test('past 100 sessions a series groups by month: its top set, its volume, a best in it (R21)', () => {
  const s = daily('2026-08-01', 120);
  const series = localExerciseSeries(s, bench.id, { range: 'all', today: '2026-12-30' })!;
  expect(series.sessions).toBe(120);
  expect(series.bucket).toBe('month');
  expect(series.points.map((p) => p.day)).toEqual(['2026-08-01', '2026-09-01', '2026-10-01', '2026-11-01']);
  const august = series.points[0]!;
  expect(august).toMatchObject({ weight_g: 47_500, reps: 5, best: true, session_id: null });
  // 31 sets of 5 reps, barbell: 10 at 40, 10 at 42.5, 10 at 45, 1 at 47.5 kg.
  expect(august.volume_g).toBe((10 * 40_000 + 10 * 42_500 + 10 * 45_000 + 47_500) * 5);
});

test('training days count each day once and a week is fulfilled at the target', () => {
  const s = daily('2026-12-21', 3);
  const reply = localTrainingDays(s, { range: '4w', today: '2026-12-23' });
  expect(reply.weeks).toHaveLength(4);
  expect(reply.weeks.at(-1)).toEqual({
    start: '2026-12-21',
    count: 3,
    fulfilled: 3 >= reply.target,
    days: ['2026-12-21', '2026-12-22', '2026-12-23'],
  });
});
