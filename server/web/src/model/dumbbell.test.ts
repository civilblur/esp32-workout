/** The cases of `firmware/tests/host/session/dumbbell_load_test.cpp`, one to one, and the equipment mockup's. */
import { describe, expect, test } from 'vitest';
import { snapshotOf } from '../../test/snapshot';
import { findNextLoad, getLoadWork, planDumbbell, resetLoadWork } from './dumbbell';
import { MAX_PLATE_COUNT } from './records';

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

  test('the_next_load_the_owned_plates_make_lighter_or_heavier_than_the_weight_entered', () => {
    const max = 500_000;
    // Two dumbbells, so a side has one 2.5 and two 0.5s at most: 1.25, 2.25, 3.25, 6.25, 7.25 and 8.25 kg.
    expect(findNextLoad(8000, 1, handle, plates, 2, max)).toBe(8250); // what 8 kg loads, in one tap
    expect(findNextLoad(8000, -1, handle, plates, 2, max)).toBe(7250);
    expect(findNextLoad(7250, 1, handle, plates, 2, max)).toBe(8250);
    expect(findNextLoad(7250, -1, handle, plates, 2, max)).toBe(6250);
    expect(findNextLoad(6250, -1, handle, plates, 2, max)).toBe(3250);
    expect(findNextLoad(3250, 1, handle, plates, 2, max)).toBe(6250);
    expect(findNextLoad(2250, -1, handle, plates, 2, max)).toBe(1250);
    // Past what the plates make (a weight from the form): back down to the heaviest they make, nothing heavier.
    expect(findNextLoad(9250, -1, handle, plates, 2, max)).toBe(8250);
    expect(findNextLoad(9250, 1, handle, plates, 2, max)).toBeNull();
    expect(findNextLoad(8250, 1, handle, plates, 2, max)).toBeNull();
    // One dumbbell has every plate to itself.
    expect(findNextLoad(8250, 1, handle, plates, 1, max)).toBe(9250);
  });

  test('no_next_load_past_the_bare_handle_past_the_most_or_without_handles', () => {
    const max = 500_000;
    expect(findNextLoad(1250, -1, handle, plates, 2, max)).toBeNull();
    expect(findNextLoad(1000, -1, handle, plates, 2, max)).toBeNull();
    expect(findNextLoad(1000, 1, handle, plates, 2, max)).toBe(1250); // the bare handle
    expect(findNextLoad(0, 1, handle, plates, 2, max)).toBe(1250);
    expect(findNextLoad(6250, 1, handle, plates, 2, 7000)).toBeNull();
    expect(findNextLoad(6250, 1, handle, plates, 2, 7250)).toBe(7250);
    // No plates: the bare handle is the one load.
    expect(findNextLoad(8000, 1, handle, [], 2, max)).toBeNull();
    expect(findNextLoad(8000, -1, handle, [], 2, max)).toBe(1250);
    expect(findNextLoad(8000, 1, { ...handle, count: 1 }, plates, 2, max)).toBeNull();
  });

  test('big_plates_only_the_next_load_is_a_plate_a_side_away', () => {
    const big = plates.filter((plate) => plate.weightG !== 500);
    expect(findNextLoad(1250, 1, handle, big, 2, 500_000)).toBe(6250);
    expect(findNextLoad(6250, -1, handle, big, 2, 500_000)).toBe(1250);
    expect(findNextLoad(4000, 1, handle, big, 2, 500_000)).toBe(6250);
    expect(findNextLoad(6250, 1, handle, big, 2, 500_000)).toBeNull(); // one 2.5 a side is all four
  });

  // A synced plate record may hold any number: no table grows that large (security review).
  test('a_huge_plate_count_or_weight_builds_no_huge_table', () => {
    const max = 500_000;
    const many = plates.map((plate) => ({ ...plate, count: Number.MAX_SAFE_INTEGER }));
    many.push(many.at(-1)!); // two records of the same weight
    expect(findNextLoad(8000, 1, handle, many, 2, max)).toBe(8250);
    expect(findNextLoad(max, 1, handle, many, 2, max)).toBeNull();
    expect(findNextLoad(max + 1000, -1, handle, many, 2, max)).toBe(499_250); // 1.25 + 2 x 249: the most under max
    expect(planDumbbell(8000, handle, many, 2)).not.toBeNull();

    const heavy = [...plates, { weightG: 2_000_000_000, count: 4 }];
    expect(findNextLoad(8000, 1, handle, heavy, 2, max)).toBe(8250); // a plate past every load is left out
    const plan = planDumbbell(Number.MAX_SAFE_INTEGER, handle, heavy, 2)!;
    expect(plan.ideal.sidePlatesG).not.toContain(2_000_000_000);
    // A caller's most past the form's is held to it.
    expect(findNextLoad(max, 1, handle, many, 2, Number.MAX_SAFE_INTEGER)).toBeNull();
  });

  test('a_handle_heavier_than_the_most_has_no_next_load', () => {
    const huge = { ...handle, weightG: 600_000 };
    expect(findNextLoad(0, 1, huge, plates, 2, 500_000)).toBeNull();
    expect(findNextLoad(700_000, -1, huge, plates, 2, 500_000)).toBeNull();
  });

  test('a_negative_handle_weight_builds_no_table_past_max', () => {
    const negative = { ...handle, weightG: Number.MIN_SAFE_INTEGER };
    const many = plates.map((plate) => ({ ...plate, count: MAX_PLATE_COUNT }));
    const next = findNextLoad(500_000, -1, negative, many, 2, 500_000);
    expect(next).not.toBeNull();
    expect(next!).toBeLessThanOrEqual(500_000);
    expect(planDumbbell(8000, negative, many, 2)).not.toBeNull();
  });

  test('a_huge_or_zero_dumbbell_count_divides_safely', () => {
    const plenty = { ...handle, count: Number.MAX_SAFE_INTEGER };
    const huge = Number.MAX_SAFE_INTEGER;
    // So many dumbbells share the plates that none is left a side: the bare handle only.
    expect(planDumbbell(8000, plenty, plates, huge)!.shortages).not.toEqual([]);
    expect(findNextLoad(8000, 1, plenty, plates, huge, 500_000)).toBeNull();
    expect(findNextLoad(8000, -1, plenty, plates, huge, 500_000)).toBe(1250);
    // Zero is one dumbbell.
    expect(findNextLoad(8250, 1, handle, plates, 0, 500_000)).toBe(9250);
    expect(planDumbbell(8000, handle, plates, 0)).not.toBeNull();
  });

  test('past_32_plate_weights_the_lightest_are_left_out', () => {
    const hundred = Array.from({ length: 100 }, (_, i) => ({ weightG: (i + 1) * 250, count: 4 }));
    // The 32 heaviest are 17.25 to 25 kg: the lightest load past the bare handle has one 17.25 a side.
    expect(findNextLoad(1250, 1, handle, hundred, 2, 500_000)).toBe(1250 + 2 * 17_250);
    expect(planDumbbell(8000, handle, hundred, 2)).not.toBeNull();
  });

  // The worst plate set the record limits let through: 32 light weights, 1000 of each, one dumbbell, a weight far past
  // the most. The work stays bounded (a tap must not stall the page), and the result is still the nearest load.
  test('the_worst_plate_set_does_bounded_work', () => {
    const worst = Array.from({ length: 32 }, (_, i) => ({ weightG: (i + 1) * 250, count: MAX_PLATE_COUNT }));
    resetLoadWork();
    const plan = planDumbbell(1_000_000, handle, worst, 1)!;
    expect(plan.ideal.loadedG).toBeLessThanOrEqual(1_250 + 500_000 + 2 * (8_000 + 250)); // planned to 500 kg at most
    expect(plan.shortages).toEqual([]);
    expect(getLoadWork()).toBeLessThan(1_500_000);
    resetLoadWork();
    expect(findNextLoad(250_000, 1, handle, worst, 1, 500_000)).toBe(250_250);
    expect(findNextLoad(250_000, -1, handle, worst, 1, 500_000)).toBe(249_750);
    expect(getLoadWork()).toBeLessThan(1_000_000);
  });

  test('fewest_plates_then_the_heavier_also_with_many_weights', () => {
    // 3 kg a side from 2.5, 1.25, 0.5 and 0.25 kg plates: 2.5 + 0.5 (two plates), not 1.25 + 1.25 + 0.5.
    const four = [2500, 1250, 500, 250].map((weightG) => ({ weightG, count: 8 }));
    expect(planDumbbell(7250, handle, four, 2)!.ideal).toEqual({ loadedG: 7250, sidePlatesG: [2500, 500] });
    // 2.5 a side as 1.25 + 1.25 or 2.5: one plate wins.
    expect(planDumbbell(6250, handle, four, 2)!.ideal).toEqual({ loadedG: 6250, sidePlatesG: [2500] });
    // 1.5 a side: 1.25 + 0.25 (two plates, the heavier first) before 0.5 + 0.5 + 0.5.
    expect(planDumbbell(4250, handle, four, 2)!.ideal).toEqual({ loadedG: 4250, sidePlatesG: [1250, 250] });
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
