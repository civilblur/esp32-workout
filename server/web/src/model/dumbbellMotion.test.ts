/**
 * The cases of `firmware/tests/host/ui_kit/dumbbell_motion_test.cpp`, one to one: which plates stay, come off and go
 * on, the off-then-on timing, the end collar always outside the plates drawn, no two plates drawn overlapping,
 * retargeting from what is shown, and the exact end.
 */
import { describe, expect, test } from 'vitest';

import {
  countKeptPlates,
  DumbbellMotion,
  easeOut,
  PLATE_PHASE_MS,
  PLATE_RUN_MS,
  PLATE_SLIDE,
  type DumbbellFrame,
  type PlateFrame,
  type PlateTarget,
} from './dumbbellMotion';

const RUN = PLATE_RUN_MS;
const PHASE = PLATE_PHASE_MS;
const SLIDE = PLATE_SLIDE;
/** Floating point's own error, far under a pixel. */
const EPSILON = 1e-9;

/** A side from the grip outwards: 2.5 kg plates 26 wide, 0.5 kg ones 18, 4 apart, from x 160 leftwards. */
function makeSide(weightsG: number[], isMissing = false): PlateTarget[] {
  let edge = 160;
  return weightsG.map((weightG) => {
    const w = weightG >= 2500 ? 26 : 18;
    const plate = { weightG, isMissing, x: edge - w, w, isNamed: true, labelY: 0 };
    edge -= w + 4;
    return plate;
  });
}

/** A plate's left edge to the end collar's: the gap and the collar. */
const COLLAR_OFFSET = 4 + 6;

const endOf = (side: PlateTarget[]) => (side.length === 0 ? 160 - 6 : side.at(-1)!.x - COLLAR_OFFSET);

/** The end collar stands outside every plate drawn, and no two plates drawn overlap (plates pass no plate). */
function expectCollarOutside(frame: DumbbellFrame) {
  const drawn = frame.plates.filter((plate) => plate.opa > 0);
  for (const plate of drawn) expect(frame.endX).toBeLessThanOrEqual(plate.x - COLLAR_OFFSET + EPSILON);
  drawn.sort((a, b) => b.x - a.x); // from the grip
  for (let i = 1; i < drawn.length; ++i) {
    expect(drawn[i]!.x + drawn[i]!.w).toBeLessThanOrEqual(drawn[i - 1]!.x + EPSILON);
  }
}

/** The frame shows exactly these plates where they end. */
function expectAtRest(frame: DumbbellFrame, side: PlateTarget[]) {
  expect(
    frame.plates.map(({ weightG, isMissing, x, w, opa, labelOpa, labelY }) => ({
      weightG,
      isMissing,
      x,
      w,
      opa,
      labelOpa,
      labelY,
    })),
  ).toEqual(
    side.map(({ weightG, isMissing, x, w, isNamed, labelY }) => ({
      weightG,
      isMissing,
      x,
      w,
      opa: 1,
      labelOpa: isNamed ? 1 : 0,
      labelY,
    })),
  );
  expect(frame.endX).toBe(endOf(side));
  expect(frame.isMoving).toBe(false);
}

const looks = (frame: DumbbellFrame) =>
  frame.plates.map(({ weightG, x, w, opa, labelOpa }) => ({ weightG, x, w, opa, labelOpa }));

function makeShown(side: PlateTarget[]) {
  const motion = new DumbbellMotion(COLLAR_OFFSET);
  motion.show(side, endOf(side));
  return motion;
}

function findPlate(frame: DumbbellFrame, weightG: number, nth = 0): PlateFrame | undefined {
  return frame.plates.filter((plate) => plate.weightG === weightG)[nth];
}

/** The motion as it stands, copied: a retarget can be tried on it without changing the original. */
const copyOf = (motion: DumbbellMotion) =>
  Object.assign(Object.create(DumbbellMotion.prototype), structuredClone(motion)) as DumbbellMotion;

describe('dumbbell_motion', () => {
  test('the plates both sides share from the grip outwards stay', () => {
    const light = makeSide([2500, 500]);
    expect(countKeptPlates(light, makeSide([2500, 500, 500]))).toBe(2);
    expect(countKeptPlates(makeSide([2500, 500, 500]), light)).toBe(2);
    expect(countKeptPlates(makeSide([2500, 500, 500, 500]), makeSide([2500, 2500]))).toBe(1);
    expect(countKeptPlates(makeSide([500]), makeSide([2500, 500]))).toBe(0);
    expect(countKeptPlates([], light)).toBe(0);
    expect(countKeptPlates(light, light)).toBe(2);
    // The look is not the plate: a plate turned missing stays on.
    expect(countKeptPlates(light, makeSide([2500, 500], true))).toBe(2);
  });

  test('ease-out from 0 to full, fast first, exact at the end', () => {
    expect(easeOut(0, RUN)).toBe(0);
    expect(easeOut(RUN, RUN)).toBe(1);
    expect(easeOut(RUN + 50, RUN)).toBe(1);
    expect(easeOut(0, 0)).toBe(1);
    expect(easeOut(RUN / 2, RUN)).toBe(0.875); // 1 - 0.5³
    let last = -1;
    for (let ms = 0; ms <= RUN; ms += 10) {
      const eased = easeOut(ms, RUN);
      expect(eased).toBeGreaterThanOrEqual(last);
      expect(eased).toBeGreaterThanOrEqual(ms / RUN); // ahead of an even pace
      last = eased;
    }
  });

  test('shown at once, nothing moves', () => {
    const side = makeSide([2500, 500, 500]);
    const motion = makeShown(side);
    expectAtRest(motion.frame(0), side);
    expectAtRest(motion.frame(12345), side);
    expect(motion.isMoving(0)).toBe(false);
  });

  test('a plate goes on after the end collar has stepped out of its way', () => {
    const from = makeSide([2500, 500]);
    const to = makeSide([2500, 500, 500]);
    const motion = makeShown(from);
    motion.moveTo(to, endOf(to), 1000);
    expect(motion.isMoving(1000)).toBe(true);

    const start = motion.frame(1000);
    expect(start.plates).toHaveLength(3);
    expect(start.plates[2]!.x).toBe(to[2]!.x - SLIDE); // outwards of its place, unseen
    expect(start.plates[2]!.opa).toBe(0);
    expect(start.plates[2]!.labelOpa).toBe(0);
    expect(start.endX).toBe(endOf(from));
    expect(start.plates[0]!.x).toBe(to[0]!.x); // the others stay put
    expect(start.plates[1]!.x).toBe(to[1]!.x);

    // The first half: the collar steps out past where the plate comes from; the plate waits.
    const stepping = motion.frame(1000 + PHASE / 2);
    expect(stepping.plates[2]!.opa).toBe(0);
    expect(stepping.endX).toBeLessThan(endOf(from));
    expect(motion.frame(1000 + PHASE).endX).toBe(to[2]!.x - SLIDE - COLLAR_OFFSET);

    // The second half: the plate slides on, the collar just outside it.
    const on = motion.frame(1000 + PHASE + PHASE / 2);
    expect(on.plates[2]!.x).toBeGreaterThan(to[2]!.x - SLIDE);
    expect(on.plates[2]!.x).toBeLessThan(to[2]!.x);
    expect(on.plates[2]!.opa).toBeGreaterThan(0);
    expect(on.plates[2]!.opa).toBeLessThan(1);
    expect(on.isMoving).toBe(true);
    expectCollarOutside(on);

    expectAtRest(motion.frame(1000 + RUN), to);
    expect(motion.isMoving(1000 + RUN)).toBe(false);
  });

  test('a plate comes off outwards, gone before it is dropped, then the collar comes back in', () => {
    const from = makeSide([2500, 500, 500]);
    const to = makeSide([2500, 500]);
    const motion = makeShown(from);
    motion.moveTo(to, endOf(to), 500);

    const start = motion.frame(500);
    expect(start.plates).toHaveLength(3);
    expect(looks(start)).toEqual(looks(makeShown(from).frame(0))); // the tap's frame is the old load
    expect(start.endX).toBe(endOf(from));

    let lastX = from[2]!.x;
    let lastOpa = 1;
    for (let ms = 10; ms < PHASE; ms += 10) {
      const leaving = findPlate(motion.frame(500 + ms), 500, 1);
      if (ms <= 100) expect(leaving).toBeDefined();
      if (!leaving) break; // faded out: not drawn any more
      expect(leaving.x).toBeLessThanOrEqual(lastX); // outwards
      expect(leaving.opa).toBeLessThanOrEqual(lastOpa);
      lastX = leaving.x;
      lastOpa = leaving.opa;
    }
    // Gone at half the run, then the collar comes back in.
    const gone = motion.frame(500 + PHASE);
    expect(findPlate(gone, 500, 1)).toBeUndefined();
    expect(gone.endX).toBe(from[2]!.x - SLIDE - COLLAR_OFFSET);
    const back = motion.frame(500 + PHASE + PHASE / 2);
    expect(back.endX).toBeGreaterThan(gone.endX);
    expect(back.endX).toBeLessThan(endOf(to));
    expectAtRest(motion.frame(500 + RUN), to);
  });

  test('off, then on, half the run each', () => {
    const from = makeSide([2500, 500, 500, 500, 500]);
    const to = makeSide([2500, 2500]);
    const motion = makeShown(from);
    motion.moveTo(to, endOf(to), 0);

    // While the 0.5s come off, the new 2.5 waits outside, unseen.
    const off = motion.frame(PHASE / 2);
    const incoming = findPlate(off, 2500, 1)!;
    expect(incoming.opa).toBe(0);
    expect(incoming.x).toBe(to[1]!.x - SLIDE);
    const outgoing = findPlate(off, 500)!;
    expect(outgoing.opa).toBeGreaterThan(0);
    expect(outgoing.opa).toBeLessThan(1);

    // At half the run the 0.5s are gone; then the 2.5 goes on.
    const half = motion.frame(PHASE);
    expect(findPlate(half, 500)).toBeUndefined();
    expect(findPlate(half, 2500, 1)!.opa).toBe(0);
    const on = motion.frame(PHASE + PHASE / 2);
    expect(findPlate(on, 2500, 1)!.opa).toBeGreaterThan(0);
    expect(findPlate(on, 2500, 1)!.x).toBeGreaterThan(to[1]!.x - SLIDE);

    expectAtRest(motion.frame(RUN), to);
  });

  test('the end collar never stands over a plate drawn', () => {
    const loads = [
      [2500],
      [2500, 500],
      [2500, 500, 500],
      [2500, 2500],
      [500, 500],
      [2500, 2500, 500],
      [2500, 500, 500, 500, 500],
      [],
      [500],
      [2500, 500],
    ];
    // Every pair of loads, and a tap in the middle of each run (also the reverse).
    for (let a = 0; a < loads.length; ++a) {
      for (let b = 0; b < loads.length; ++b) {
        for (const at of [40, 140, 160, 260]) {
          const from = makeSide(loads[a]!);
          const to = makeSide(loads[b]!);
          const next = makeSide(loads[(b + 3) % loads.length]!);
          const motion = makeShown(from);
          motion.moveTo(to, endOf(to), 0);
          for (let ms = 0; ms < at; ms += 5) expectCollarOutside(motion.frame(ms));
          motion.moveTo(next, endOf(next), at);
          for (let ms = at; ms <= at + RUN; ms += 5) expectCollarOutside(motion.frame(ms));
          expectAtRest(motion.frame(at + RUN), next);
        }
      }
    }
  });

  test('a new target starts from what is shown, nothing jumps', () => {
    const a = makeSide([2500, 500]);
    const b = makeSide([2500, 500, 500, 500]);
    const c = makeSide([2500, 2500]);
    const motion = makeShown(a);
    motion.moveTo(b, endOf(b), 0);
    for (const at of [10, 60, 140, 151, 299]) {
      const retargeted = copyOf(motion);
      const before = retargeted.frame(at);
      retargeted.moveTo(c, endOf(c), at);
      // The frame at the tap is the one just before it, but for plates not seen (fully faded) that are left out.
      const after = retargeted.frame(at);
      const seen = (frame: DumbbellFrame) => looks(frame).filter((plate) => plate.opa > 0);
      expect(after.endX).toBe(before.endX);
      expect(seen(after)).toHaveLength(seen(before).length);
      for (const plate of seen(before)) expect(seen(after)).toContainEqual(plate);
      // Frame to frame the collar moves smoothly: never a jump of a plate's slide.
      let last = after.endX;
      for (let ms = at + 5; ms <= at + RUN; ms += 5) {
        const { endX } = retargeted.frame(ms);
        expect(Math.abs(endX - last)).toBeLessThan(SLIDE);
        last = endX;
      }
      expectAtRest(retargeted.frame(at + RUN), c);
    }
  });

  test('a plate on its way off that the new load wants back turns around', () => {
    const withIt = makeSide([2500, 500, 500]);
    const without = makeSide([2500, 500]);
    const motion = makeShown(withIt);
    motion.moveTo(without, endOf(without), 0);
    const going = findPlate(motion.frame(90), 500, 1)!;
    motion.moveTo(withIt, endOf(withIt), 90);
    // One outer 0.5, never two: the one coming off is the one going back on, and it keeps its id.
    for (let ms = 90; ms <= 90 + RUN; ms += 15) expect(motion.frame(ms).plates).toHaveLength(3);
    const back = findPlate(motion.frame(90 + 30), 500, 1)!;
    expect(back.id).toBe(going.id);
    expect(back.x).toBeGreaterThan(going.x); // inwards again
    expect(back.opa).toBeGreaterThan(going.opa); // brighter again
    expectAtRest(motion.frame(90 + RUN), withIt);
  });

  test('a fast run of taps leaves no backlog', () => {
    const motion = makeShown(makeSide([2500]));
    let last: PlateTarget[] = [];
    let at = 0;
    for (const weights of [
      [2500, 500],
      [2500, 500, 500],
      [2500, 500, 500, 500],
      [2500, 2500],
      [2500, 2500, 500],
      [2500, 500],
    ]) {
      last = makeSide(weights);
      motion.moveTo(last, endOf(last), at);
      at += 40;
    }
    const lastTap = at - 40;
    expect(motion.isMoving(lastTap + RUN - 1)).toBe(true);
    expectAtRest(motion.frame(lastTap + RUN), last);
    expect(motion.isMoving(lastTap + RUN)).toBe(false);
  });

  test('the same target again changes nothing, the run keeps its end', () => {
    const from = makeSide([2500]);
    const to = makeSide([2500, 500]);
    const motion = makeShown(from);
    motion.moveTo(to, endOf(to), 0);
    const before = motion.frame(100);
    motion.moveTo(to, endOf(to), 100);
    expect(motion.frame(100)).toEqual(before);
    expectAtRest(motion.frame(RUN), to);
  });

  test("a plate's look changes at once, its place does not", () => {
    const owned = makeSide([2500, 500]);
    const missing = makeSide([2500, 500], true);
    const motion = makeShown(owned);
    motion.moveTo(missing, endOf(missing), 0);
    const frame = motion.frame(0);
    expect(frame.plates[0]!.isMissing).toBe(true);
    expect(frame.plates[1]!.isMissing).toBe(true);
    expectAtRest(motion.frame(RUN), missing);
  });

  test('plates that stay move to their new places (a narrowed side), and a label to its new line', () => {
    const from = makeSide([2500, 500]);
    const to = makeSide([2500, 500]);
    to[1] = { ...to[1]!, x: to[1]!.x - 10, w: 12, isNamed: false, labelY: 16 };
    const motion = makeShown(from);
    motion.moveTo(to, endOf(to), 0);
    const middle = motion.frame(PHASE);
    expect(middle.plates[1]!.x).toBeLessThan(from[1]!.x);
    expect(middle.plates[1]!.x).toBeGreaterThan(to[1]!.x);
    expect(middle.plates[1]!.w).toBeLessThan(from[1]!.w);
    expect(middle.plates[1]!.labelOpa).toBeLessThan(1);
    expect(middle.plates[1]!.labelOpa).toBeGreaterThan(0);
    expect(middle.plates[1]!.labelY).toBeGreaterThan(0);
    expect(middle.plates[1]!.labelY).toBeLessThan(16);
    expectCollarOutside(middle);
    const end = motion.frame(RUN);
    expect(end.plates[1]!.x).toBe(to[1]!.x);
    expect(end.plates[1]!.labelOpa).toBe(0);
    expect(end.plates[1]!.labelY).toBe(16);
  });

  // The fast − − − run from 8.25 to 3.25 kg (2.5 + 0.5 + 0.5 → 2.5 + 0.5 → 2.5 → 0.5 + 0.5) within one run: the 0.5
  // that was coming off from the second place must not stay there while a plate inside it comes off and another goes on.
  test('a plate turns around only where every plate inside it stays', () => {
    const taps = [[2500, 500], [2500], [500, 500]];
    for (const gap of [20, 50, 100, 140]) {
      const motion = makeShown(makeSide([2500, 500, 500]));
      let at = 0;
      for (const weights of taps) {
        const side = makeSide(weights);
        motion.moveTo(side, endOf(side), at);
        for (let ms = at; ms < at + gap; ms += 5) expectCollarOutside(motion.frame(ms));
        at += gap;
      }
      for (let ms = at - gap; ms <= at - gap + RUN; ms += 5) expectCollarOutside(motion.frame(ms));
      expectAtRest(motion.frame(at - gap + RUN), makeSide([500, 500]));
    }
  });

  test('on a full sleeve plates and the collar stay inside the drawing', () => {
    const left = 8; // the sleeve's tail: the collar never further out
    const motion = new DumbbellMotion(COLLAR_OFFSET, left);
    // A side whose outermost plate stands near the drawing's edge.
    const full = makeSide([2500, 2500, 2500, 2500, 500]).map((plate) => ({ ...plate, x: plate.x - 2 })); // collar at 10
    const fewer = full.slice(0, -1);
    motion.show(fewer, fewer.at(-1)!.x - COLLAR_OFFSET);
    motion.moveTo(full, full.at(-1)!.x - COLLAR_OFFSET, 0);
    for (let ms = 0; ms <= RUN; ms += 5) {
      const frame = motion.frame(ms);
      expect(frame.endX).toBeGreaterThanOrEqual(left);
      for (const plate of frame.plates) expect(plate.x).toBeGreaterThanOrEqual(left + COLLAR_OFFSET);
      expectCollarOutside(frame);
    }
    motion.moveTo(fewer, fewer.at(-1)!.x - COLLAR_OFFSET, 1000);
    for (let ms = 1000; ms <= 1000 + RUN; ms += 5) {
      const frame = motion.frame(ms);
      expect(frame.endX).toBeGreaterThanOrEqual(left);
      for (const plate of frame.plates) expect(plate.x).toBeGreaterThanOrEqual(left + COLLAR_OFFSET);
    }
  });

  test("the run's parts replay the frames: each plate eases from its look to its look in its half", () => {
    const from = makeSide([2500, 500, 500]);
    const to = makeSide([2500, 2500]);
    const motion = makeShown(from);
    motion.moveTo(to, endOf(to), 1000);
    const { startMs, plates, collar } = motion.run;
    expect(startMs).toBe(1000);
    expect(collar.isStepping).toBe(true);
    for (const ms of [0, 40, 100, 150, 200, 260, 300]) {
      const frame = motion.frame(1000 + ms);
      for (const part of plates) {
        const local = Math.min(Math.max(ms - part.startMs, 0), part.endMs - part.startMs);
        const eased = easeOut(local, part.endMs - part.startMs);
        const drawn = frame.plates.find((plate) => plate.id === part.id);
        if (!drawn) continue; // gone
        expect(drawn.x).toBeCloseTo(part.from.x + (part.to.x - part.from.x) * eased, 9);
        expect(drawn.opa).toBeCloseTo(part.from.opa + (part.to.opa - part.from.opa) * eased, 9);
      }
      const base =
        ms < PHASE
          ? collar.fromX + (collar.middleX - collar.fromX) * easeOut(ms, PHASE)
          : collar.middleX + (collar.toX - collar.middleX) * easeOut(ms - PHASE, RUN - PHASE);
      expect(frame.endX).toBeCloseTo(base, 9);
    }
  });
});
