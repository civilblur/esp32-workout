/**
 * The dumbbell drawing's plates as they move (DESIGN-LANGUAGE "Motion", model/dumbbellMotion.ts): a small store the
 * drawing reads with `useSyncExternalStore`, and the player that plays a run's parts with the Web Animations API, so
 * the browser runs them (transform and opacity only) and a test sees them as animations.
 */
import { easingValues } from '../../ds';
import {
  DumbbellMotion,
  PLATE_PHASE_MS,
  PLATE_RUN_MS,
  type CollarPath,
  type PlateTarget,
  type ShownPlate,
} from '../../model/dumbbellMotion';

/** The drawing's run: one load change, played once. */
export interface PlateRun {
  startMs: number;
  plates: readonly ShownPlate[];
  collar: CollarPath;
}

/** What the drawing shows: each plate where its part of the run ends, the shaft's end, the view's left edge. */
export interface PlateView {
  plates: readonly ShownPlate[];
  endX: number;
  /** The drawing's left edge, units: it never moves in while the drawing is shown (a lighter load keeps the view). */
  edge: number;
  /** The run to play, or none (shown at once, or played). */
  run: PlateRun | null;
}

/** The ease-out of the device's plates (`easeOut`), as the browser plays it. */
const SETTLE = `cubic-bezier(${easingValues.settle.join(', ')})`;

export class PlateStore {
  private readonly motion: DumbbellMotion;
  private view: PlateView;
  private phone: boolean;
  private readonly listeners = new Set<() => void>();

  constructor(collarOffset: number, targets: PlateTarget[], endX: number, edge: number, phone: boolean) {
    this.motion = new DumbbellMotion(collarOffset, edge);
    this.motion.show(targets, endX);
    this.phone = phone;
    this.view = this.build(edge, null);
  }

  readonly subscribe = (listener: () => void) => {
    this.listeners.add(listener);
    return () => {
      this.listeners.delete(listener);
    };
  };

  readonly getSnapshot = () => this.view;

  /**
   * A new load (or the same one at another width). With `moves`, the plates slide from what is shown now; else the
   * load shows at once. `edge`: the view's left edge for this load, kept further out if it was (but at a new width).
   */
  update(targets: PlateTarget[], endX: number, edge: number, phone: boolean, moves: boolean): void {
    const kept = phone === this.phone ? Math.min(this.view.edge, edge) : edge;
    this.phone = phone;
    this.motion.minEndX = kept;
    if (!this.motion.isAt(targets, endX)) {
      if (moves) this.motion.moveTo(targets, endX, performance.now());
      else this.motion.show(targets, endX);
      this.set(this.build(kept, moves ? this.motion.run : null));
    } else if (kept !== this.view.edge) {
      this.set({ ...this.view, edge: kept });
    }
  }

  /** The run has played: the plates that came off go, and nothing plays again on a later render. */
  settle(run: PlateRun): void {
    if (this.view.run === run) this.set(this.build(this.view.edge, null));
  }

  private build(edge: number, run: PlateRun | null): PlateView {
    const { plates, collar } = this.motion.run;
    return {
      plates: run ? plates : plates.filter((plate) => plate.part !== 'comesOff'),
      endX: collar.toX,
      edge,
      run,
    };
  }

  private set(view: PlateView): void {
    this.view = view;
    for (const listener of this.listeners) listener();
  }
}

/** The parts of the drawing a run moves, found in it by their data attributes. */
export interface PlateParts {
  /** A plate's two copies (left, then right) by its id; each holds its label. */
  plates: (id: number) => Element[];
  label: (plate: Element) => Element | null;
  /** The shaft's two ends (left, then right) and its two pairs of lines. */
  ends: Element[];
  lines: Element[];
}

/** From the sleeve's line ends (under the inner collars) outwards, so the lines stretch from there. */
export interface SleeveGeometry {
  leftInner: number;
  rightInner: number;
}

/**
 * Plays a run in the drawing: every plate eases from its look at the run's start to its end over its half (or the
 * whole run), the shaft's ends with the end collar's path. Each animation fills backwards only, so what is left after
 * it is the drawing's own (the end of the run), and it is timed from the run's start, so a late effect stays in step.
 * Returns the animations, to cancel when a new run starts.
 */
export function playRun(parts: PlateParts, run: PlateRun, sleeve: SleeveGeometry): Animation[] {
  const animations: Animation[] = [];
  const animate = (element: Element, keyframes: Keyframe[], startMs: number, endMs: number, easing = SETTLE) => {
    if (typeof element.animate !== 'function') return;
    const animation = element.animate(keyframes, {
      delay: startMs,
      duration: endMs - startMs,
      easing,
      fill: 'backwards',
    });
    animation.startTime = run.startMs;
    animations.push(animation);
  };

  for (const plate of run.plates) {
    const dx = plate.from.x - plate.to.x;
    const dy = plate.from.labelY - plate.to.labelY;
    const fades = plate.from.opa !== plate.to.opa;
    parts.plates(plate.id).forEach((element, index) => {
      const sign = index === 0 ? 1 : -1; // the right side mirrors the left
      if (dx !== 0 || fades) {
        animate(
          element,
          [
            { transform: `translateX(${sign * dx}px)`, opacity: plate.from.opa },
            { transform: 'translateX(0px)', opacity: plate.to.opa },
          ],
          plate.startMs,
          plate.endMs,
        );
      }
      const label = parts.label(element);
      if (dy !== 0 && label) {
        animate(
          label,
          [{ transform: `translateY(${dy}px)` }, { transform: 'translateY(0px)' }],
          plate.startMs,
          plate.endMs,
        );
      }
    });
  }

  // The shaft's end goes where the end collar goes: out past the plates, then in (or straight, with no plate going
  // on or coming off). Its lines stretch from under the inner collar, so their stroke keeps its width.
  const { fromX, middleX, toX, isStepping } = run.collar;
  if (fromX !== toX || (isStepping && middleX !== toX)) {
    const path = isStepping ? [fromX, middleX, toX] : [fromX, toX];
    const offsets = isStepping ? [0, PLATE_PHASE_MS / PLATE_RUN_MS, 1] : [0, 1];
    // Each half eases on its own (the effect itself is linear).
    const frames = (value: (x: number) => string) =>
      path.map((x, i) => ({ offset: offsets[i], easing: SETTLE, transform: value(x) }));
    // Both sleeves are as long, from their inner ends: the left one's length says how far.
    const stretch = (inner: number) => (x: number) => {
      const scale = (sleeve.leftInner - x) / (sleeve.leftInner - toX);
      return `translateX(${inner}px) scaleX(${scale}) translateX(${-inner}px)`;
    };
    parts.ends.forEach((end, index) => {
      const sign = index === 0 ? 1 : -1;
      animate(
        end,
        frames((x) => `translateX(${sign * (x - toX)}px)`),
        0,
        PLATE_RUN_MS,
        'linear',
      );
    });
    parts.lines.forEach((line, index) => {
      const inner = index === 0 ? sleeve.leftInner : sleeve.rightInner;
      animate(line, frames(stretch(inner)), 0, PLATE_RUN_MS, 'linear');
    });
  }
  return animations;
}
