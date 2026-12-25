/** The cases of `firmware/tests/host/session/dumbbell_load_test.cpp`, one to one, and the equipment mockup's. */
import { describe, expect, test } from 'vitest';
import { snapshotOf } from '../../test/snapshot';
import { planDumbbell } from './dumbbell';

// The seeds' handle (1.25 kg, 2 owned) and plates (2.5 kg x 4, 0.5 kg x 8).
const handle = snapshotOf().handles[0]!;
const plates = snapshotOf().plates;

const withCounts = (counts: Record<number, number>) =>
  plates.map((plate) => ({ ...plate, count: counts[plate.weightG] ?? plate.count }));

describe('dumbbell_load', () => {
  test('the_nearest_load_its_plates_and_the_other_side', () => {
    expect(planDumbbell(8000, handle, plates, 2)).toEqual({
      enteredG: 8000,
      handleG: 1250,
      ideal: { loadedG: 8250, sidePlatesG: [2500, 500, 500] },
      shortages: [],
      other: { loadedG: 7250, sidePlatesG: [2500, 500] },
      isOtherLighter: true,
    });
  });

  test('not_enough_plates', () => {
    const plan = planDumbbell(8000, handle, withCounts({ 500: 6 }), 2)!;
    expect(plan.ideal).toEqual({ loadedG: 8250, sidePlatesG: [2500, 500, 500] });
    expect(plan.shortages).toEqual([{ plateG: 500, needed: 8, owned: 6 }]);
    expect(plan.other).toEqual({ loadedG: 7250, sidePlatesG: [2500, 500] });
    expect(plan.isOtherLighter).toBe(true);
  });

  test('a_tie_goes_to_the_lighter_load', () => {
    const plan = planDumbbell(7750, handle, plates, 2)!;
    expect(plan.ideal).toEqual({ loadedG: 7250, sidePlatesG: [2500, 500] });
    expect(plan.other).toEqual({ loadedG: 8250, sidePlatesG: [2500, 500, 500] });
    expect(plan.isOtherLighter).toBe(false);
  });

  test('an_exact_weight_has_no_other_load', () => {
    const plan = planDumbbell(8250, handle, plates, 2)!;
    expect(plan.ideal.loadedG).toBe(8250);
    expect(plan.other).toBeNull();
  });

  test('below_the_handle_the_handle_alone', () => {
    const plan = planDumbbell(1000, handle, plates, 2)!;
    expect(plan.ideal).toEqual({ loadedG: 1250, sidePlatesG: [] });
    expect(plan.shortages).toEqual([]);
    expect(plan.other).toBeNull();
  });

  test('fewest_plates_a_tie_to_the_heavier_plates', () => {
    const many = [500, 1500, 1000, 2000].map((weightG) => ({ weightG, count: 20 }));
    // 3 kg a side: 2 + 1, not 1.5 + 1.5.
    expect(planDumbbell(7250, handle, many, 2)!.ideal.sidePlatesG).toEqual([2000, 1000]);
  });

  test('not_enough_handles', () => {
    const one = { ...handle, count: 1 };
    expect(planDumbbell(8000, one, plates, 2)).toBeNull();
    expect(planDumbbell(8000, one, plates, 1)).not.toBeNull();
  });

  test('no_plates_and_hidden_ones_do_not_count', () => {
    expect(planDumbbell(8000, handle, [], 2)!.ideal).toEqual({ loadedG: 1250, sidePlatesG: [] });
    const hidden = plates.map((plate) => ({ ...plate, hidden: true }));
    expect(planDumbbell(8000, handle, hidden, 2)!.ideal).toEqual({ loadedG: 1250, sidePlatesG: [] });
  });

  test('smaller_owned_plates_that_make_the_nearest_load_are_no_shortage', () => {
    const small = withCounts({ 500: 28, 2500: 0 });
    const plan = planDumbbell(8000, handle, small, 2)!;
    expect(plan.ideal).toEqual({ loadedG: 8250, sidePlatesG: Array(7).fill(500) });
    expect(plan.shortages).toEqual([]);
    expect(plan.other).toEqual({ loadedG: 7250, sidePlatesG: Array(6).fill(500) });
    expect(plan.isOtherLighter).toBe(true);

    const twenty = withCounts({ 500: 20, 2500: 0 });
    const one = planDumbbell(8000, handle, twenty, 1)!; // twenty are enough for one dumbbell
    expect(one.ideal).toEqual(plan.ideal);
    expect(one.shortages).toEqual([]);
    // Not for two: the plates it would take with any number of each are named short.
    const two = planDumbbell(8000, handle, twenty, 2)!;
    expect(two.ideal).toEqual({ loadedG: 8250, sidePlatesG: [2500, 500, 500] });
    expect(two.shortages).toEqual([{ plateG: 2500, needed: 4, owned: 0 }]);
  });
});

test('the equipment mockup case', () => {
  const owned = [
    { weightG: 2500, count: 4 },
    { weightG: 500, count: 8 },
  ];
  const p = planDumbbell(8000, { weightG: 1250, count: 2 }, owned, 2)!;
  expect(p.ideal).toEqual({ loadedG: 8250, sidePlatesG: [2500, 500, 500] });
  expect(p.other).toEqual({ loadedG: 7250, sidePlatesG: [2500, 500] });
  expect(p.isOtherLighter).toBe(true);
  expect(p.shortages).toEqual([]);
});
