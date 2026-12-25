import { expect, test } from 'vitest';
import { decemberMs, TrainingLog } from '../../test/trainingLog';
import type { TrainingDaysReply } from '../api/types';
import { addDays } from './days';
import { fulfilledThisYear, lastSession, thisWeek } from './summary';

test('last session two days ago', () => {
  const log = new TrainingLog();
  const a = log.state.routines[0]!.id;
  log.addDone(a, 1, decemberMs(18));
  const last = log.addDone(a, 0, decemberMs(21));
  log.addSession(decemberMs(22), a); // no set: not a last session
  expect(lastSession(log.snapshot(), '2026-12-23')).toEqual({
    sessionId: last.id,
    day: '2026-12-21',
    daysAgo: 2,
    routineName: 'Routine A',
    variantName: 'A1',
  });
});

test('a hidden session and a hidden set are no last session', () => {
  const log = new TrainingLog();
  expect(lastSession(log.snapshot(), '2026-12-23')).toBeNull();
  const session = log.addSession(decemberMs(21));
  const set = log.addSet(session, log.state.exercises[0]!.id, decemberMs(21));
  expect(lastSession(log.snapshot(), '2026-12-23')).toMatchObject({ routineName: null, variantName: null });
  set.hidden = true;
  expect(lastSession(log.snapshot(), '2026-12-23')).toBeNull();
  set.hidden = false;
  session.hidden = true;
  session.changedAtMs = decemberMs(22);
  expect(lastSession(log.snapshot(), '2026-12-23')).toBeNull();
});

test('the last session is the one of the newest day, then of the latest set', () => {
  const log = new TrainingLog();
  const bench = log.state.exercises[0]!.id;
  const evening = log.addSession(decemberMs(21, 18));
  log.addSet(evening, bench, decemberMs(21, 18));
  const morning = log.addSession(decemberMs(21, 8));
  log.addSet(morning, bench, decemberMs(21, 8));
  // Logged later than both, but its day is older.
  log.addSet(log.addSession(decemberMs(19)), bench, decemberMs(22));
  expect(lastSession(log.snapshot(), '2026-12-23')?.sessionId).toBe(evening.id);
});

/** `count` weeks from `first` on, the first `fulfilled` of them fulfilled. */
const weeks = (first: string, count: number, fulfilled: number): TrainingDaysReply['weeks'] =>
  Array.from({ length: count }, (_, i) => ({
    start: addDays(first, 7 * i),
    count: i < fulfilled ? 2 : 0,
    fulfilled: i < fulfilled,
    days: [],
  }));

test('this week and the year', () => {
  // ISO 2026 starts on Monday 29 December 2025; 2026-12-23 is in its week 52.
  const reply: TrainingDaysReply = {
    range: '1y',
    target: 2,
    weeks: [...weeks('2025-12-29', 51, 40), { start: '2026-12-21', count: 1, fulfilled: false, days: ['2026-12-21'] }],
  };
  expect(thisWeek(reply, '2026-12-23')).toEqual({ count: 1, target: 2 });
  expect(fulfilledThisYear(reply, '2026-12-23')).toEqual({ fulfilled: 40, weeks: 51 });
});

test('a week of last year and a missing current week', () => {
  const reply: TrainingDaysReply = { range: '1y', target: 3, weeks: weeks('2025-12-15', 4, 4) };
  // 15 and 22 December are weeks of 2025; 29 December is week 1 of 2026.
  expect(fulfilledThisYear(reply, '2026-01-14')).toEqual({ fulfilled: 2, weeks: 2 });
  expect(thisWeek(reply, '2026-01-14')).toEqual({ count: 0, target: 3 });
});

/** `all` when training began before ISO 2026, its first week of 2026 fulfilled. */
const allWeeks: TrainingDaysReply = { range: 'all', target: 2, weeks: weeks('2025-12-22', 54, 2) };

test.each([
  ['28 December 2026, the first day of week 53', '2026-12-28', 52],
  ['1 January 2027, still in week 53 of 2026', '2027-01-01', 52],
  ['17 June 2026, week 25', '2026-06-17', 24],
])('the year counts every week before this one: %s', (_name, today, past) => {
  expect(fulfilledThisYear(allWeeks, today)).toEqual({ fulfilled: 1, weeks: past });
});

test('weeks before the first training day count too', () => {
  // `all` starts at the first training week: here the week before 30 December.
  const reply: TrainingDaysReply = { range: 'all', target: 2, weeks: weeks('2026-12-21', 2, 1) };
  expect(fulfilledThisYear(reply, '2026-12-30')).toEqual({ fulfilled: 1, weeks: 52 });
});
