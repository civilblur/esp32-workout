import { expect, test } from 'vitest';
import { snapshotOf } from '../../test/snapshot';
import { itemOf } from '../../test/trainingLog';
import type { Routine } from './records';
import { dropEmptyVariants, withoutExercise } from './routineRules';

const [twists, curls] = ['ce68dd0c262217333f28c5beb9fc3c3e', 'f85a5714fb28f81b36e8d89512ce4fb2'];
const routineA = snapshotOf().routines[0]!;
const hasBlock = (r: Routine) => r.items.some((item) => item.kind === 'variant_block');

test('an emptied variant goes', () => {
  const a = { ...routineA, variants: [routineA.variants[0]!, [itemOf(twists!)]] };
  const left = withoutExercise(a, twists!);
  expect(left.variants).toEqual([routineA.variants[0]]);
  expect(hasBlock(left)).toBe(true);
  expect(a.variants).toHaveLength(2); // the given routine is not changed
});

test('the last variant gone takes the block', () => {
  const left = withoutExercise({ ...routineA, variants: [[itemOf(twists!)]] }, twists!);
  expect(left.variants).toEqual([]);
  expect(hasBlock(left)).toBe(false);
  expect(left.items).toHaveLength(4);
});

test('an exercise goes from the items and every variant', () => {
  const squats = '3dc2b587efdd71d81810a42c910d4fd0';
  const a = { ...routineA, variants: [[itemOf(squats), itemOf(curls!)], [itemOf(twists!), itemOf(squats)]] };
  const left = withoutExercise(a, squats);
  expect(left.items).toEqual(routineA.items.slice(1));
  expect(left.variants).toEqual([[itemOf(curls!)], [itemOf(twists!)]]);
});

test('a block without variants goes', () => {
  expect(hasBlock(dropEmptyVariants({ ...routineA, variants: [[], []] }))).toBe(false);
});
