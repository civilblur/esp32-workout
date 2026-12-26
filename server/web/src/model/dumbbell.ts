/**
 * How to load one dumbbell for a weight (GLOSSARY "Dumbbell view", E9-E11a): the port of the device's
 * `session/src/model/dumbbell_load.cpp`. Weights are per dumbbell, in grams.
 */

export interface DumbbellLoad {
  /** The handle and both sides. */
  loadedG: number;
  /** One side, heaviest first (nearest the grip). */
  sidePlatesG: number[];
}

/** A plate weight there are not enough of for all the dumbbells. */
export interface PlateShortage {
  plateG: number;
  needed: number;
  owned: number;
}

export interface DumbbellPlan {
  enteredG: number;
  handleG: number;
  /**
   * The makeable load nearest the entered weight, however many plates are owned (a tie: lighter); made from the owned
   * plates when they can make it, with smaller ones if need be.
   */
  ideal: DumbbellLoad;
  /** What `ideal` needs beyond the owned plates, heaviest first. */
  shortages: PlateShortage[];
  /**
   * Another load the owned plates make: without shortages the nearest on the other side of the entered weight (none
   * when `ideal` is exact or there is none on that side), with shortages the nearest (a tie: lighter).
   */
  other: DumbbellLoad | null;
  /** Than the entered weight. */
  isOtherLighter: boolean;
}

const STEP_G = 250;

interface PlateType {
  /** Its weight in `STEP_G`. */
  steps: number;
  owned: number;
}

/** How many plates of each type make one side, heaviest type first. */
interface Side {
  plates: number;
  perType: number[];
}

/** Fewer plates; with as many, the heavier ones. */
function isBetter(a: Side, b: Side): boolean {
  if (a.plates !== b.plates) return a.plates < b.plates;
  const first = a.perType.findIndex((n, type) => n !== b.perType[type]);
  return first >= 0 && a.perType[first]! > b.perType[first]!;
}

/**
 * The best side for each sum up to `maxSteps` (null: the plates can't make it), `limits[i]` plates of type i at most.
 */
function makeSides(types: PlateType[], limits: number[], maxSteps: number): (Side | null)[] {
  const sides: (Side | null)[] = Array<Side | null>(maxSteps + 1).fill(null);
  sides[0] = { plates: 0, perType: types.map(() => 0) };
  types.forEach(({ steps }, type) => {
    // From the top, so sides[sum - n * steps] does not hold this type yet.
    for (let sum = maxSteps; sum >= steps; --sum) {
      for (let n = 1; n <= Math.min(limits[type]!, Math.trunc(sum / steps)); ++n) {
        const rest = sides[sum - n * steps];
        if (!rest) continue;
        const withType = { plates: rest.plates + n, perType: rest.perType.with(type, n) };
        const best = sides[sum];
        if (!best || isBetter(withType, best)) sides[sum] = withType;
      }
    }
  });
  return sides;
}

function makeLoad(handleG: number, types: PlateType[], side: Side, steps: number): DumbbellLoad {
  return {
    loadedG: handleG + 2 * steps * STEP_G,
    sidePlatesG: types.flatMap((type, i) => Array<number>(side.perType[i]!).fill(type.steps * STEP_G)),
  };
}

/** The load nearest `enteredG` among those `isWanted` accepts; a tie: the lighter. */
function findNearest(
  enteredG: number,
  handleG: number,
  types: PlateType[],
  sides: (Side | null)[],
  isWanted: (loadedG: number) => boolean = () => true,
): DumbbellLoad | null {
  let nearest: DumbbellLoad | null = null;
  sides.forEach((side, steps) => {
    if (!side) return;
    const loadedG = handleG + 2 * steps * STEP_G;
    if (!isWanted(loadedG)) return;
    // Loads rise with steps, so only a nearer one replaces a lighter one.
    if (nearest && Math.abs(loadedG - enteredG) >= Math.abs(nearest.loadedG - enteredG)) return;
    nearest = makeLoad(handleG, types, side, steps);
  });
  return nearest;
}

/**
 * `null` when fewer handles are owned than dumbbells. Plates are used in 250 g steps: a hidden plate, and one whose
 * weight is not a positive multiple of 250 g, is left out.
 */
export function planDumbbell(
  enteredG: number,
  handle: { weightG: number; count: number },
  plates: { weightG: number; count: number; hidden?: boolean }[],
  dumbbells: number,
): DumbbellPlan | null {
  const needed = Math.max(dumbbells, 1);
  if (handle.count < needed) return null;

  const owned = new Map<number, number>(); // steps -> count
  for (const plate of plates) {
    if (plate.hidden || plate.weightG <= 0 || plate.weightG % STEP_G !== 0) continue;
    const steps = plate.weightG / STEP_G;
    owned.set(steps, (owned.get(steps) ?? 0) + Math.max(plate.count, 0));
  }
  const types: PlateType[] = [...owned]
    .map(([steps, count]) => ({ steps, owned: count }))
    .sort((a, b) => b.steps - a.steps);
  const any = types.map(() => Number.POSITIVE_INFINITY);
  const perDumbbellSide = types.map((type) => Math.trunc(type.owned / (2 * needed)));

  // The first sum past the entered weight is within one heaviest plate of it, with owned plates as with any number.
  const target = Math.trunc(Math.max(enteredG - handle.weightG, 0) / (2 * STEP_G));
  const maxSteps = types.length === 0 ? 0 : target + 1 + types[0]!.steps;

  const handleG = handle.weightG;
  // The handle alone is always makeable, so there is a nearest load.
  let ideal = findNearest(enteredG, handleG, types, makeSides(types, any, maxSteps))!;
  const sides = makeSides(types, perDumbbellSide, maxSteps);
  // The owned plates may make the same load with smaller ones: then that is the load, and nothing is short (E7).
  const idealSteps = (ideal.loadedG - handleG) / (2 * STEP_G);
  const ownedSide = sides[idealSteps];
  if (ownedSide) ideal = makeLoad(handleG, types, ownedSide, idealSteps);

  const shortages = types.flatMap((type) => {
    const plateG = type.steps * STEP_G;
    const wanted = 2 * needed * ideal.sidePlatesG.filter((g) => g === plateG).length;
    return wanted > type.owned ? [{ plateG, needed: wanted, owned: type.owned }] : [];
  });

  let other: DumbbellLoad | null = null;
  if (shortages.length > 0) {
    other = findNearest(enteredG, handleG, types, sides);
  } else if (ideal.loadedG !== enteredG) {
    const wantsHeavier = ideal.loadedG < enteredG;
    other = findNearest(enteredG, handleG, types, sides, (loadedG) =>
      wantsHeavier ? loadedG > enteredG : loadedG < enteredG,
    );
  }
  const isOtherLighter = other !== null && other.loadedG < enteredG;
  return { enteredG, handleG, ideal, shortages, other, isOtherLighter };
}
