/** The cases of `firmware/tests/host/suggestion/suggestion_test.cpp`, one to one. */
import { describe, expect, test } from 'vitest';
import { decemberMs, itemOf, TrainingLog } from '../../test/trainingLog';
import { lastSession } from './summary';
import { isStartable, nextVariant, sessionMuscles, suggestNext, variantName } from './suggestion';

const HOUR = 3_600_000;
const NOW = decemberMs(24);

const suggest = (log: TrainingLog, nowMs = NOW) => suggestNext(log.snapshot(), nowMs);

function seeds() {
  const log = new TrainingLog();
  const [a, b] = log.state.routines.map((r) => r.id) as [string, string];
  return { log, a, b };
}

const rested = (days: number, ...groups: string[]) => ({ kind: 'rested', groups, days });

describe('suggestion', () => {
  test('rotation_starts_at_the_first', () => {
    const { log, a } = seeds();
    expect(suggest(log)).toEqual({ routineId: a, variantIndex: 0, reason: { kind: 'next_in_rotation' } });
  });

  test('rotation_alternates_routines_and_variants', () => {
    const { log, a, b } = seeds();
    log.addDone(a, 0, decemberMs(19));
    expect(suggest(log)).toMatchObject({ routineId: b, variantIndex: 0 });
    log.addDone(b, 0, decemberMs(21));
    expect(suggest(log)).toMatchObject({ routineId: a, variantIndex: 1 });
    log.addDone(a, 1, decemberMs(22));
    log.addDone(b, 1, decemberMs(23));
    expect(suggest(log)).toMatchObject({ routineId: a, variantIndex: 0 });
  });

  test('rotation_skips_sessions_and_routines_outside_it', () => {
    const log = TrainingLog.bare();
    const a = log.addRoutine('core');
    const b = log.addRoutine('core');
    const c = log.addRoutine('core');
    const outside = log.addRoutine('core');
    log.state.rotation = { ...new TrainingLog().state.rotation!, routineIds: [a, b, c] };
    log.addDone(b, -1, decemberMs(21));
    log.addDone(outside, -1, decemberMs(22));
    log.addSession(decemberMs(23), c); // no set: not counted
    expect(suggest(log)).toMatchObject({ routineId: c, variantIndex: -1 });
    log.state.routines[2]!.hidden = true; // c
    expect(suggest(log)?.routineId).toBe(a);
    // The last one was hidden since: the rotation goes on from its place.
    log.state.routines[2]!.hidden = false;
    log.state.routines[1]!.hidden = true; // b
    expect(suggest(log)?.routineId).toBe(c);
  });

  test('add_core_when_due_and_the_pick_has_none', () => {
    const log = TrainingLog.bare();
    const press = log.addRoutine('chest');
    const core = log.addRoutine('core');
    log.state.rotation = { ...new TrainingLog().state.rotation!, routineIds: [press] };
    expect(suggest(log)?.reason).toEqual({ kind: 'next_in_rotation_add_core' });
    log.addDone(core, -1, decemberMs(20)); // last week
    log.addDone(core, -1, decemberMs(21));
    expect(suggest(log)?.reason).toEqual({ kind: 'next_in_rotation_add_core' });
    log.addDone(core, -1, decemberMs(22));
    expect(suggest(log)?.reason).toEqual({ kind: 'next_in_rotation' });
  });

  test('most_rested_wins', () => {
    const { log, a, b } = seeds();
    log.state.rotation = null;
    log.addDone(a, 0, NOW - 5 * 24 * HOUR);
    log.addDone(b, 0, NOW - 24 * HOUR);
    // Traps were never trained: rested, but with no days, so not named.
    expect(suggest(log)).toEqual({ routineId: a, variantIndex: 1, reason: rested(5, 'quads', 'chest') });
  });

  test('not_done_yet', () => {
    const { log, a } = seeds();
    log.state.rotation = null;
    // A1 has more groups than B1.
    expect(suggest(log)).toEqual({ routineId: a, variantIndex: 0, reason: { kind: 'not_done_yet' } });
  });

  test('rested_from_48_hours_and_two_groups_longest_first', () => {
    const log = TrainingLog.bare();
    const three = log.addRoutine('back', 'biceps', 'traps');
    const ages = [48, 100, 72]; // back, biceps, traps
    ages.forEach((age, i) => {
      const at = NOW - age * HOUR;
      log.addSet(log.addSession(at, three), log.state.exercises[i]!.id, at);
    });
    expect(suggest(log)?.reason).toEqual(rested(3, 'biceps', 'traps'));
    // A millisecond short of 48 h is not rested; one dated group is named alone.
    log.state.sets[0]!.loggedAtMs = NOW - 48 * HOUR + 1;
    log.state.sets[1]!.loggedAtMs = NOW - HOUR;
    expect(suggest(log)?.reason).toEqual(rested(3, 'traps'));
  });

  test('tie_goes_to_the_one_done_longest_ago_never_first', () => {
    const log = TrainingLog.bare();
    const first = log.addRoutine('chest');
    const second = log.addRoutine('back');
    log.addDone(second, -1, decemberMs(18));
    log.addDone(first, -1, decemberMs(19));
    // Core is due, but neither has it.
    expect(suggest(log)).toMatchObject({ routineId: second, reason: { kind: 'rested' } });
    const never = log.addRoutine('quads');
    expect(suggest(log)).toMatchObject({ routineId: never, reason: { kind: 'not_done_yet' } });
  });

  test('core_due_breaks_a_tie', () => {
    const log = TrainingLog.bare();
    const press = log.addRoutine('chest');
    const core = log.addRoutine('core');
    log.addDone(press, -1, decemberMs(19));
    log.addDone(core, -1, decemberMs(21));
    expect(suggest(log)).toMatchObject({ routineId: core, reason: { kind: 'core_due' } });
    // Core won anyway as the one done longest ago: the reason is not core.
    log.state.sessions[0]!.startedAtMs = decemberMs(22);
    log.state.sets[0]!.loggedAtMs = decemberMs(22);
    expect(suggest(log)).toMatchObject({ routineId: core, reason: { kind: 'rested' } });
  });

  test('hidden_exercises_are_not_part_of_a_routine', () => {
    const log = TrainingLog.bare();
    const press = log.addRoutine('chest', 'core');
    log.state.rotation = { ...new TrainingLog().state.rotation!, routineIds: [press] };
    expect(suggest(log)?.reason).toEqual({ kind: 'next_in_rotation' });
    log.state.exercises[1]!.hidden = true;
    expect(suggest(log)?.reason).toEqual({ kind: 'next_in_rotation_add_core' });
  });

  test('rested_days_are_calendar_days_as_on_home', () => {
    const log = TrainingLog.bare();
    const press = log.addRoutine('chest');
    log.addDone(press, -1, decemberMs(21, 20)); // Monday evening
    const now = decemberMs(24, 7); // Thursday morning
    expect(suggest(log, now)?.reason).toEqual(rested(3, 'chest'));
    expect(lastSession(log.snapshot(), '2026-12-24')?.daysAgo).toBe(3);
  });

  test('rested_days_count_from_the_sessions_day', () => {
    const log = TrainingLog.bare();
    const press = log.addRoutine('chest');
    const late = log.addSession(decemberMs(20, 23, 30), press);
    log.addSet(late, log.state.exercises[0]!.id, decemberMs(21, 0, 40));
    expect(suggest(log, decemberMs(24, 7))?.reason).toEqual(rested(4, 'chest'));
  });

  // The device reads no exercise from a record without a name.
  test('an exercise without a stored name is none', () => {
    const log = TrainingLog.bare();
    const nameless = log.addRoutine('chest');
    log.state.exercises[0]!.raw = {};
    expect(suggest(log)).toBeNull();

    const press = log.addRoutine('chest');
    log.addDone(nameless, -1, NOW - HOUR); // its set trains no group
    log.addDone(press, -1, decemberMs(21));
    expect(suggest(log)).toMatchObject({ routineId: press, reason: rested(3, 'chest') });
  });

  test('no_reason_when_nothing_is_rested', () => {
    const log = TrainingLog.bare();
    const press = log.addRoutine('chest');
    const row = log.addRoutine('back');
    log.addDone(row, -1, NOW - 30 * HOUR);
    log.addDone(press, -1, NOW - 20 * HOUR);
    expect(suggest(log)).toEqual({ routineId: row, variantIndex: -1, reason: { kind: 'none' } });
  });

  test('no_reason_when_the_rested_groups_have_no_days', () => {
    const log = TrainingLog.bare();
    const press = log.addRoutine('chest', 'traps');
    const done = log.addSession(NOW - HOUR, press);
    log.addSet(done, log.state.exercises[0]!.id, NOW - HOUR); // traps never
    expect(suggest(log)?.reason).toEqual({ kind: 'none' });
  });

  test('a_hidden_exercises_sets_still_count', () => {
    const log = TrainingLog.bare();
    const press = log.addRoutine('chest');
    const core = log.addRoutine('core');
    log.state.rotation = { ...new TrainingLog().state.rotation!, routineIds: [press] };
    log.addDone(core, -1, decemberMs(21));
    log.addDone(core, -1, decemberMs(23, 13));
    log.state.exercises[1]!.hidden = true; // the core exercise, deleted since
    expect(suggest(log)?.reason).toEqual({ kind: 'next_in_rotation' });
    // Its muscle group is still tired, too.
    log.state.rotation = null;
    const otherCore = log.addRoutine('core');
    log.state.routines[0]!.hidden = true; // press
    log.state.routines[1]!.hidden = true; // core
    log.addDone(otherCore, -1, decemberMs(19));
    expect(suggest(log)?.reason).toEqual({ kind: 'none' });
  });

  test('no_visible_routine', () => {
    expect(suggest(TrainingLog.bare())).toBeNull();
    const { log } = seeds();
    for (const routine of log.state.routines) routine.hidden = true;
    expect(suggest(log)).toBeNull();
  });

  test('a_routine_with_nothing_to_show_is_never_offered', () => {
    const { log: seeded } = seeds();
    for (const exercise of seeded.state.exercises) exercise.hidden = true;
    expect(isStartable(seeded.snapshot(), seeded.state.routines[0]!)).toBe(false);
    expect(suggest(seeded)).toBeNull();

    const log = TrainingLog.bare();
    const empty = log.addRoutine();
    const full = log.addRoutine('core');
    log.state.rotation = { ...new TrainingLog().state.rotation!, routineIds: [empty, full] };
    expect(suggest(log)?.routineId).toBe(full);
    log.state.rotation = { ...log.state.rotation!, routineIds: [empty] };
    expect(suggest(log)?.routineId).toBe(full); // most rested, the empty one left out
  });

  test('a_variant_with_nothing_to_show_is_passed_over', () => {
    const log = TrainingLog.bare();
    const id = log.addRoutine();
    const kept = log.addExercise('chest');
    const gone = log.addExercise('core');
    log.state.exercises.at(-1)!.hidden = true;
    log.state.routines[0]!.variants = [[itemOf(kept)], [itemOf(gone)]];
    log.addDone(id, 0, decemberMs(21));
    // A2 is next, and its only exercise was deleted: START would open nothing.
    expect(nextVariant(log.snapshot(), log.state.routines[0]!)).toBe(0);
    expect(suggest(log)?.variantIndex).toBe(0);
  });
});

test('a full tie goes to the first in list order', () => {
  const log = TrainingLog.bare();
  const first = log.addRoutine('chest');
  log.addRoutine('back');
  expect(suggest(log)?.routineId).toBe(first);
  log.state.routines.reverse();
  expect(suggest(log)?.routineId).not.toBe(first);
});

test('a variant is named by the short name, else the first letter', () => {
  const routine = new TrainingLog().state.routines[1]!;
  expect(variantName(routine, 1)).toBe('B2');
  expect(variantName({ ...routine, short: 'Leg' }, 0)).toBe('Leg1');
  expect(variantName({ ...routine, short: null, name: 'pull' }, 0)).toBe('P1');
  expect(variantName({ ...routine, short: '', name: 'Ärm' }, 2)).toBe('Ä3');
  expect(variantName(routine, -1)).toBe('');
});

test('a session’s muscles leave out hidden and deleted exercises', () => {
  const log = TrainingLog.bare();
  const id = log.addRoutine('chest', 'back', 'quads');
  const [chest, back, quads] = log.state.exercises;
  chest!.secondary = ['triceps', 'back'];
  back!.secondary = ['biceps'];
  quads!.secondary = ['glutes'];
  quads!.hidden = true;
  const routine = log.state.routines.find((r) => r.id === id)!;
  routine.items.push(itemOf('gone'));
  // Back is primary, so chest's helping back is not listed again.
  expect(sessionMuscles(log.snapshot(), routine, -1)).toEqual({
    primary: ['chest', 'back'],
    secondary: ['triceps', 'biceps'],
  });
});
