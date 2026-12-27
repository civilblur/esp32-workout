/**
 * How to load one dumbbell for a weight (GLOSSARY "Dumbbell view", E9-E11a): the port of the device's
 * `session/src/model/dumbbell_load.cpp`. Weights are per dumbbell, in grams.
 */
import { MAX_HANDLE_WEIGHT_G, MAX_PLATE_WEIGHT_G } from './records';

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
/** The form's most: no table grows with a wrong weight (the device's `kMostPlannedG`). */
const MOST_PLANNED_G = 500_000;
/** Only the heaviest plate weights count. */
const MOST_PLATE_TYPES = 32;
/** A sum the plates can't make. */
const NONE = 0xffff;

/** The tables' inner steps since `resetLoadWork`: the tests pin its bound. */
let loadWork = 0;
export const resetLoadWork = () => {
  loadWork = 0;
};
export const getLoadWork = () => loadWork;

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

/**
 * For every sum up to `maxSteps`, the best side: fewest plates; with as many, the most of the heaviest type, then of
 * the next (`limits[i]` plates of type i at most). Built as the fewest plates making each sum from the types from i on
 * (a layer per i), each count split into 1, 2, 4, … parts, so the work is sums × Σ log(count) and no side is copied; a
 * side is rebuilt from the layers only when asked for.
 */
class Sides {
  readonly size: number;
  private readonly limits: number[] = [];
  private readonly layers: Uint16Array; // (types + 1) layers of `size` sums

  constructor(
    private readonly types: PlateType[],
    limits: number[],
    maxSteps: number,
  ) {
    const size = maxSteps + 1;
    this.size = size;
    const count = types.length;
    const layers = new Uint16Array((count + 1) * size).fill(NONE);
    layers[count * size] = 0; // no types: only nothing
    for (let type = count - 1; type >= 0; --type) {
      const { steps } = types[type]!;
      const limit = Math.min(limits[type]!, Math.trunc(maxSteps / steps));
      this.limits[type] = limit;
      const base = type * size;
      layers.copyWithin(base, base + size, base + 2 * size);
      let left = limit;
      for (let part = 1; left > 0; part *= 2) {
        const take = Math.min(part, left);
        left -= take;
        const span = take * steps;
        for (let sum = maxSteps; sum >= span; --sum) {
          ++loadWork;
          const rest = layers[base + sum - span]!;
          if (rest !== NONE && rest + take < layers[base + sum]!) layers[base + sum] = rest + take;
        }
      }
    }
    this.layers = layers;
  }

  has(sum: number): boolean {
    return this.layers[sum] !== NONE;
  }

  /** The best side of a sum it has: the most of each type in turn that still leaves the fewest plates. */
  get(sum: number): Side {
    const side: Side = { plates: this.layers[sum]!, perType: this.types.map(() => 0) };
    let left = side.plates;
    this.types.forEach(({ steps }, type) => {
      for (let n = Math.min(this.limits[type]!, Math.trunc(sum / steps)); n >= 0; --n) {
        ++loadWork;
        if (this.layers[(type + 1) * this.size + sum - n * steps] !== left - n) continue;
        side.perType[type] = n;
        sum -= n * steps;
        left -= n;
        break;
      }
    });
    return side;
  }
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
  sides: Sides,
  isWanted: (loadedG: number) => boolean = () => true,
): DumbbellLoad | null {
  let nearest: number | null = null; // in steps; the side is built once, at the end
  for (let steps = 0; steps < sides.size; ++steps) {
    if (!sides.has(steps)) continue;
    const loadedG = handleG + 2 * steps * STEP_G;
    if (!isWanted(loadedG)) continue;
    // Loads rise with steps, so only a nearer one replaces a lighter one.
    if (nearest !== null && Math.abs(loadedG - enteredG) >= Math.abs(handleG + 2 * nearest * STEP_G - enteredG))
      continue;
    nearest = steps;
  }
  return nearest === null ? null : makeLoad(handleG, types, sides.get(nearest), nearest);
}

interface OwnedPlate {
  weightG: number;
  count: number;
  hidden?: boolean;
}

/**
 * Each usable plate weight in `STEP_G` and how many are owned, heaviest first, at most `MOST_PLATE_TYPES` of them (the
 * lightest go). A hidden plate, and one whose weight is no positive multiple of `STEP_G` or past what a plate can be, is
 * left out.
 */
function collectOwned(plates: OwnedPlate[]): PlateType[] {
  const owned = new Map<number, number>(); // steps -> count
  for (const plate of plates) {
    const { weightG } = plate;
    if (plate.hidden || !(weightG > 0) || weightG > MAX_PLATE_WEIGHT_G || weightG % STEP_G !== 0) continue;
    const steps = weightG / STEP_G;
    owned.set(steps, (owned.get(steps) ?? 0) + Math.max(Number.isFinite(plate.count) ? plate.count : 0, 0));
  }
  return [...owned]
    .map(([steps, count]) => ({ steps, owned: count }))
    .sort((a, b) => b.steps - a.steps)
    .slice(0, MOST_PLATE_TYPES);
}

/** How many of `count` a side of each of `dumbbells` dumbbells gets (none at all is one dumbbell). */
const sharePerSide = (count: number, dumbbells: number) => Math.trunc(count / (2 * Math.max(dumbbells, 1)));

/** The handle's weight as `parseRecord` holds it. */
const handleWeight = (weightG: number) => Math.min(Math.max(weightG, 0), MAX_HANDLE_WEIGHT_G);

/**
 * `null` when fewer handles are owned than dumbbells. Plates are used in 250 g steps: a hidden plate, and one whose
 * weight is not a positive multiple of 250 g, is left out.
 */
export function planDumbbell(
  enteredG: number,
  handle: { weightG: number; count: number },
  plates: OwnedPlate[],
  dumbbells: number,
): DumbbellPlan | null {
  const needed = Math.max(dumbbells, 1);
  if (handle.count < needed) return null;
  const handleG = handleWeight(handle.weightG);

  const types = collectOwned(plates);
  const any = types.map(() => Number.POSITIVE_INFINITY);
  const perDumbbellSide = types.map((type) => sharePerSide(type.owned, needed));

  // The first sum past the entered weight is within one heaviest plate of it, with owned plates as with any number.
  const target = Math.trunc(Math.min(Math.max(enteredG - handleG, 0), MOST_PLANNED_G) / (2 * STEP_G));
  const maxSteps = types.length === 0 ? 0 : target + 1 + types[0]!.steps;

  // The handle alone is always makeable, so there is a nearest load.
  let ideal = findNearest(enteredG, handleG, types, new Sides(types, any, maxSteps))!;
  const sides = new Sides(types, perDumbbellSide, maxSteps);
  // The owned plates may make the same load with smaller ones: then that is the load, and nothing is short (E7).
  const idealSteps = (ideal.loadedG - handleG) / (2 * STEP_G);
  if (sides.has(idealSteps)) ideal = makeLoad(handleG, types, sides.get(idealSteps), idealSteps);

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

/**
 * The dumbbell view's − and + (GLOSSARY "Dumbbell view"): the next load the owned plates make for every dumbbell,
 * lighter (`direction` < 0) or heavier (`direction` > 0) than `enteredG`, at most `maxG`. `null`: no such load (lighter
 * than the bare handle, heavier than the plates make or than `maxG`), or too few handles. The port of the device's
 * `find_next_load`.
 */
export function findNextLoad(
  enteredG: number,
  direction: number,
  handle: { weightG: number; count: number },
  plates: OwnedPlate[],
  dumbbells: number,
  maxG: number,
): number | null {
  const needed = Math.max(dumbbells, 1);
  const handleG = handleWeight(handle.weightG);
  const mostG = Math.min(maxG, MOST_PLANNED_G);
  if (handle.count < needed || direction === 0 || handleG > mostG || handle.weightG > mostG) return null;
  const types = collectOwned(plates);
  const perDumbbellSide = types.map((type) => sharePerSide(type.owned, needed));
  // A side with every owned plate it can have, in steps.
  const most = types.reduce((sum, type, i) => sum + type.steps * perDumbbellSide[i]!, 0);
  // No side past mostG: the table never has more than mostG / (2 × STEP_G) + 1 entries.
  const cap = Math.max(0, Math.trunc((mostG - handleG) / (2 * STEP_G)));
  const mostSteps = Math.min(Math.max(most, 0), cap);
  const sides = new Sides(types, perDumbbellSide, mostSteps);
  // The sides the plates make, as loads, from the bare handle up: the nearest past enteredG.
  let next: number | null = null;
  for (let steps = 0; steps <= mostSteps; ++steps) {
    if (!sides.has(steps)) continue;
    const loadedG = handleG + 2 * steps * STEP_G;
    if (direction > 0 && loadedG > enteredG) return loadedG;
    if (direction < 0 && loadedG < enteredG) next = loadedG;
  }
  return direction < 0 ? next : null;
}
