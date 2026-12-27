/**
 * The dumbbell drawing's plate motion as pure numbers (GLOSSARY "Dumbbell view", DESIGN-LANGUAGE "Motion"): the port
 * of the device's `ui_kit/src/model/dumbbell_motion.cpp`. When the load changes, the plates both loads share from the
 * grip outwards stay and move to their new places; the rest come off at the sleeve's outer end (slide outwards and
 * fade, gone before they are dropped), then the new ones go on there (slide inwards and fade in). A run is
 * `PLATE_RUN_MS`, ease-out, once: plates come off in its first half and go on in its second. The end collar (on the
 * web: the shaft's end) never stands over a plate drawn: it steps out ahead of the plates going on (in the first half)
 * and comes back in after the plates coming off are gone (in the second). A new load while a run plays starts a new run
 * from what is shown then: nothing jumps and nothing queues, and a plate on its way off that the new load wants back
 * turns around, but only where every plate inside it stays.
 *
 * Places are the drawing's units on its left side (the right side mirrors it); outwards is a smaller x. Times are ms of
 * one clock (`performance.now()`). Opacities are 0..1. The web adds `labelY` (the line a plate's weight is written on),
 * which moves like a place.
 */

export const PLATE_RUN_MS = 300;
/** Plates off (and the collar out), then on (and the collar in). */
export const PLATE_PHASE_MS = 150;
/** How far outside its place a plate comes on from, or goes off to. */
export const PLATE_SLIDE = 24;

/** A plate where a load puts it. */
export interface PlateTarget {
  weightG: number;
  /** Not enough owned. */
  isMissing: boolean;
  /** Left edge, units. */
  x: number;
  w: number;
  /** Its weight is written under it. */
  isNamed: boolean;
  /** The line its weight is written on. */
  labelY: number;
}

/** How a plate looks at one moment. */
export interface PlateLook {
  x: number;
  w: number;
  opa: number;
  labelOpa: number;
  labelY: number;
}

/** A plate in one frame. */
export interface PlateFrame extends PlateLook {
  /** The same plate keeps its id from run to run, from the load it went on with until it is gone. */
  id: number;
  weightG: number;
  isMissing: boolean;
}

export interface DumbbellFrame {
  /** The load's from the grip outwards, then the ones coming off (none unseen of those). */
  plates: PlateFrame[];
  /** The end collar's left edge (the shaft's end). */
  endX: number;
  isMoving: boolean;
}

export type PlatePart = 'stays' | 'goesOn' | 'comesOff';

/** A plate's part of the run: from one look to another between two times of the run. */
export interface ShownPlate {
  id: number;
  /** For one coming off: what it was. */
  plate: PlateTarget;
  /** Its place from the grip in the load it belongs to, or came off. */
  slot: number;
  part: PlatePart;
  from: PlateLook;
  to: PlateLook;
  /** Within the run. */
  startMs: number;
  endMs: number;
}

/** The end collar's path in a run, before keeping it outside the plates. */
export interface CollarPath {
  fromX: number;
  /** Where it is at half the run, when it steps (`isStepping`): out in the first half, in in the second. */
  middleX: number;
  toX: number;
  isStepping: boolean;
}

/** How many plates two sides share from the grip outwards (same weights; the look may differ). */
export function countKeptPlates(from: readonly PlateTarget[], to: readonly PlateTarget[]): number {
  let kept = 0;
  while (kept < from.length && kept < to.length && from[kept]!.weightG === to[kept]!.weightG) ++kept;
  return kept;
}

/** 0..1 for `elapsedMs` of `durationMs`, ease-out (cubic): fast first, slowing into place. 1 at and past the end. */
export function easeOut(elapsedMs: number, durationMs: number): number {
  if (durationMs <= 0 || elapsedMs >= durationMs) return 1;
  const rest = 1 - Math.max(elapsedMs, 0) / durationMs;
  return 1 - rest * rest * rest;
}

const mix = (from: number, to: number, eased: number) => (eased >= 1 ? to : from + (to - from) * eased);

const lookOf = (plate: PlateTarget): PlateLook => ({
  x: plate.x,
  w: plate.w,
  opa: 1,
  labelOpa: plate.isNamed ? 1 : 0,
  labelY: plate.labelY,
});

const samePlate = (a: PlateTarget, b: PlateTarget) =>
  a.weightG === b.weightG &&
  a.isMissing === b.isMissing &&
  a.x === b.x &&
  a.w === b.w &&
  a.isNamed === b.isNamed &&
  a.labelY === b.labelY;

export class DumbbellMotion {
  private target: PlateTarget[] = [];
  private targetEndX = 0;
  private shown: ShownPlate[] = [];
  private fromEndX = 0;
  private middleEndX = 0;
  private isCollarStepping = false;
  private runStartMs = 0;
  /** 0: shown at once. */
  private runMs = 0;
  private nextId = 1;

  /**
   * `collarOffset`: from a plate's left edge to the end collar's when it stands right outside it. `minEndX`: the collar
   * never further out (the drawing's edge): plates slide less on a full sleeve.
   */
  constructor(
    private readonly collarOffset: number,
    public minEndX = Number.MIN_SAFE_INTEGER / 2,
  ) {}

  /** The load at once, nothing moving (the drawing's first load, or with reduced motion). */
  show(plates: readonly PlateTarget[], endX: number): void {
    this.target = plates.map((plate) => ({ ...plate }));
    this.targetEndX = endX;
    this.fromEndX = endX;
    this.middleEndX = endX;
    this.isCollarStepping = false;
    this.shown = plates.map((plate, slot) => ({
      id: this.nextId++,
      plate: { ...plate },
      slot,
      part: 'stays',
      from: lookOf(plate),
      to: lookOf(plate),
      startMs: 0,
      endMs: 0,
    }));
    this.runStartMs = 0;
    this.runMs = 0;
  }

  private static lookAt(shown: ShownPlate, elapsedMs: number): PlateLook {
    const length = shown.endMs - shown.startMs;
    const local = Math.min(Math.max(elapsedMs - shown.startMs, 0), length);
    const eased = easeOut(local, length);
    return {
      x: mix(shown.from.x, shown.to.x, eased),
      w: mix(shown.from.w, shown.to.w, eased),
      opa: mix(shown.from.opa, shown.to.opa, eased),
      labelOpa: mix(shown.from.labelOpa, shown.to.labelOpa, eased),
      labelY: mix(shown.from.labelY, shown.to.labelY, eased),
    };
  }

  private baseEndX(elapsedMs: number): number {
    if (!this.isCollarStepping) {
      return mix(this.fromEndX, this.targetEndX, easeOut(Math.min(elapsedMs, this.runMs), this.runMs));
    }
    if (elapsedMs < PLATE_PHASE_MS) return mix(this.fromEndX, this.middleEndX, easeOut(elapsedMs, PLATE_PHASE_MS));
    return mix(this.middleEndX, this.targetEndX, easeOut(elapsedMs - PLATE_PHASE_MS, PLATE_RUN_MS - PLATE_PHASE_MS));
  }

  /** A new load at `nowMs`. The same load as the last one changes nothing. */
  moveTo(plates: readonly PlateTarget[], endX: number, nowMs: number): void {
    if (this.isAt(plates, endX)) return;
    const elapsed = nowMs - this.runStartMs;
    const endNow = this.frame(nowMs).endX;
    const kept = countKeptPlates(this.target, plates);
    // How far a plate may slide outside x: PLATE_SLIDE, less where the collar outside it would leave the drawing.
    const room = (x: number) => Math.min(Math.max(x - this.collarOffset - this.minEndX, 0), PLATE_SLIDE);
    const unseenAt = (plate: PlateTarget): PlateLook => ({ ...lookOf(plate), opa: 0, labelOpa: 0 });
    const timeless = { startMs: 0, endMs: 0 };

    const next: ShownPlate[] = [];
    const going: ShownPlate[] = []; // were coming off already, and are still seen
    for (const shown of this.shown) {
      const now = DumbbellMotion.lookAt(shown, elapsed);
      const { id, slot } = shown;
      if (shown.part === 'comesOff') {
        if (now.opa > 0) going.push({ ...shown, from: now, to: now, ...timeless });
      } else if (slot < kept && shown.part === 'goesOn' && now.opa === 0) {
        // Still waiting outside, unseen: it waits for the plates coming off again.
        next.push({
          id,
          plate: { ...plates[slot]! },
          slot,
          part: 'goesOn',
          from: now,
          to: lookOf(plates[slot]!),
          ...timeless,
        });
      } else if (slot < kept) {
        next.push({
          id,
          plate: { ...plates[slot]! },
          slot,
          part: 'stays',
          from: now,
          to: lookOf(plates[slot]!),
          ...timeless,
        });
      } else {
        next.push({ id, plate: shown.plate, slot, part: 'comesOff', from: now, to: now, ...timeless });
      }
    }
    // A plate coming off turns around only where every plate inside it stays (none going on or waiting to) and none
    // inside it is still coming off in sight: otherwise it would stand in their way.
    let canTurn = !next.some((shown) => shown.part === 'goesOn');
    for (let slot = kept; slot < plates.length; ++slot) {
      const plate = plates[slot]!;
      const back = canTurn
        ? going.find((shown) => shown.slot === slot && shown.plate.weightG === plate.weightG)
        : undefined;
      const isInside = (shown: ShownPlate) =>
        shown !== back && shown.part === 'comesOff' && shown.from.opa > 0 && shown.from.x > back!.from.x;
      if (back && !going.some(isInside) && !next.some(isInside)) {
        next.push({
          id: back.id,
          plate: { ...plate },
          slot,
          part: 'stays',
          from: back.from,
          to: lookOf(plate),
          ...timeless,
        });
        going.splice(going.indexOf(back), 1);
        continue;
      }
      canTurn = false;
      next.push({
        id: this.nextId++,
        plate: { ...plate },
        slot,
        part: 'goesOn',
        from: unseenAt(plate),
        to: lookOf(plate),
        ...timeless,
      });
    }
    next.push(...going);

    // One slide for all the plates coming off and one for all going on, so they keep their distances (and pass no
    // plate).
    let offSlide = PLATE_SLIDE;
    let onSlide = PLATE_SLIDE;
    let hasOff = false;
    let hasOn = false;
    for (const shown of next) {
      if (shown.part === 'comesOff') {
        hasOff = true;
        offSlide = Math.min(offSlide, room(shown.from.x));
      } else if (shown.part === 'goesOn') {
        hasOn = true;
        onSlide = Math.min(onSlide, room(shown.to.x));
      }
    }
    // Plates come off in the first half of the run and go on in the second; the ones that stay move all along.
    for (const shown of next) {
      if (shown.part === 'comesOff') shown.to = { ...shown.from, x: shown.from.x - offSlide, opa: 0, labelOpa: 0 };
      if (shown.part === 'goesOn' && shown.from.opa === 0) shown.from = { ...shown.from, x: shown.to.x - onSlide };
      shown.startMs = shown.part === 'goesOn' ? PLATE_PHASE_MS : 0;
      shown.endMs = shown.part === 'comesOff' ? PLATE_PHASE_MS : PLATE_RUN_MS;
    }
    // When plates come off or go on, the collar first steps out past every plate it must not stand over (the ones
    // coming off as they slide, the ones going on where they come from, the ones staying), then comes in to the new
    // end. Each of those plates moves with the same easing over its own half, so the collar stays outside it all along.
    this.isCollarStepping = hasOff || hasOn;
    let middle = Math.min(endNow, endX);
    for (const shown of next) middle = Math.min(middle, Math.min(shown.from.x, shown.to.x) - this.collarOffset);
    this.middleEndX = middle;
    // The load's plates from the grip outwards, then the ones coming off.
    next.sort((a, b) => {
      const aOff = a.part === 'comesOff';
      const bOff = b.part === 'comesOff';
      return aOff !== bOff ? Number(aOff) - Number(bOff) : a.slot - b.slot;
    });

    this.fromEndX = endNow;
    this.targetEndX = endX;
    this.target = plates.map((plate) => ({ ...plate }));
    this.shown = next;
    this.runStartMs = nowMs;
    this.runMs = PLATE_RUN_MS;
  }

  /** This is the load it shows, or goes to. */
  isAt(plates: readonly PlateTarget[], endX: number): boolean {
    return (
      endX === this.targetEndX &&
      plates.length === this.target.length &&
      plates.every((plate, i) => samePlate(plate, this.target[i]!))
    );
  }

  frame(nowMs: number): DumbbellFrame {
    const elapsed = nowMs - this.runStartMs;
    const plates: PlateFrame[] = [];
    for (const shown of this.shown) {
      const look = DumbbellMotion.lookAt(shown, elapsed);
      if (shown.part === 'comesOff' && look.opa <= 0) continue; // gone
      plates.push({ id: shown.id, weightG: shown.plate.weightG, isMissing: shown.plate.isMissing, ...look });
    }
    // The collar never stands over a plate drawn (its path keeps it outside already but for rounding and the plates
    // that stay, which move over the whole run).
    let endX = this.baseEndX(elapsed);
    for (const plate of plates) if (plate.opa > 0) endX = Math.min(endX, plate.x - this.collarOffset);
    return { plates, endX, isMoving: this.isMoving(nowMs) };
  }

  isMoving(nowMs: number): boolean {
    return this.runMs > 0 && nowMs - this.runStartMs < this.runMs;
  }

  /** The run as parts, for a renderer that plays them itself (the Web Animations API): what each plate does when. */
  get run(): { startMs: number; plates: readonly ShownPlate[]; collar: CollarPath } {
    return {
      startMs: this.runStartMs,
      plates: this.shown,
      collar: {
        fromX: this.fromEndX,
        middleX: this.middleEndX,
        toX: this.targetEndX,
        isStepping: this.isCollarStepping,
      },
    };
  }
}
