import { snapshotOf } from '../../../../test/snapshot';
import type { Exercise, LoggedSet, Session } from '../../../model/records';
import { sessionDetail } from './sessionDetailModel';

const seed = snapshotOf();
const named = (name: string): Exercise => seed.exercises.find((e) => e.name === name)!;
const squats = named('Front squats');
const bench = named('Bench press');

const session = { id: 's', routineId: null, variant: null, day: '2026-12-22', hidden: false } as Session;

const set = (id: string, exercise: Exercise, at: number, more: Partial<LoggedSet> = {}): LoggedSet =>
  ({
    id,
    sessionId: 's',
    exerciseId: exercise.id,
    setNo: 1,
    weightG: 50_000,
    reps: 8,
    loggedAtMs: at,
    hidden: false,
    corrects: null,
    ...more,
  }) as LoggedSet;

const detailOf = (sets: LoggedSet[]) => sessionDetail(snapshotOf({ sessions: [session], sets }), 's')!;
const ids = (sets: LoggedSet[]) => detailOf(sets).groups.map((g) => g.sets.map((s) => s.id));

describe('sessionDetail', () => {
  it('groups by exercise in first-logged order', () => {
    const detail = detailOf([
      set('b2', bench, 4),
      set('a1', squats, 1),
      set('b1', bench, 2),
      set('a2', squats, 3),
      set('x', squats, 0, { sessionId: 'other' }),
    ]);
    expect(detail.groups.map((g) => [g.exercise?.name, g.sets.map((s) => s.id)])).toEqual([
      ['Front squats', ['a1', 'a2']],
      ['Bench press', ['b1', 'b2']],
    ]);
  });

  it('a corrected set shows the new values once', () => {
    const old = set('old', bench, 1, { hidden: true });
    const next = set('new', bench, 1, { corrects: 'old', weightG: 55_000 });
    expect(ids([next, old])).toEqual([['new']]);
    // Corrected twice: neither earlier value shows.
    expect(ids([old, { ...next, hidden: true }, set('newer', bench, 1, { corrects: 'new' })])).toEqual([['newer']]);
  });

  it('hiding the correcting set shows the old one, hidden', () => {
    const old = set('old', bench, 1, { hidden: true });
    const next = set('new', bench, 1, { corrects: 'old', hidden: true });
    expect(ids([next, old])).toEqual([['old', 'new']]);
  });

  it('lists the versions of a set corrected twice from the original on, whatever order they arrive in', () => {
    const v1 = set('v1', bench, 1, { hidden: true });
    const v2 = set('v2', bench, 1, { corrects: 'v1', hidden: true });
    const v3 = set('v3', bench, 1, { corrects: 'v2', hidden: true });
    expect(ids([v3, v1, v2])).toEqual([['v1', 'v2', 'v3']]);
  });

  it('numbers the sets in the order shown: two merged SET 2s are 2 and 3 (F09); nothing is left out', () => {
    // The web's set 2 and the board's set 2, logged while each was offline.
    const detail = detailOf([
      set('one', bench, 1, { setNo: 1 }),
      set('web', bench, 2, { setNo: 2 }),
      set('board', bench, 3, { setNo: 2 }),
    ]);
    const [group] = detail.groups;
    expect(group!.sets.map((s) => [s.id, group!.numberOf.get(s.id)])).toEqual([
      ['one', 1],
      ['web', 2],
      ['board', 3],
    ]);
  });

  it('an undone set has the number of the set logged in its place', () => {
    const detail = detailOf([
      set('one', bench, 1, { setNo: 1 }),
      set('undone', bench, 2, { setNo: 2, hidden: true }),
      set('again', bench, 3, { setNo: 2 }),
      set('three', bench, 4, { setNo: 3 }),
    ]);
    const [group] = detail.groups;
    expect(group!.sets.map((s) => group!.numberOf.get(s.id))).toEqual([1, 2, 2, 3]);
  });

  it('HIDE on the middle of three renumbers no other row (review M1)', () => {
    const detail = detailOf([
      set('one', bench, 1, { setNo: 1 }),
      set('two', bench, 2, { setNo: 2, hidden: true }),
      set('three', bench, 3, { setNo: 3 }),
    ]);
    const [group] = detail.groups;
    expect(group!.sets.map((s) => group!.numberOf.get(s.id))).toEqual([1, 2, 3]);
  });

  it('is null for a session the records do not hold', () => {
    expect(sessionDetail(seed, 'nothing')).toBeNull();
  });
});
