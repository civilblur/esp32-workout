/**
 * One loaded dumbbell from the side: the port of `WebEquipment.dc.html`'s drawing. When the load changes, the plates
 * slide off and on as on the device (GLOSSARY "Dumbbell view", DESIGN-LANGUAGE "Motion", mockup
 * `docs/mockups/dumbbell-motion.html`): `model/dumbbellMotion.ts` says what moves when, `dumbbellPlates.ts` plays it
 * with the Web Animations API. With reduced motion the new load shows at once.
 */
import { useLayoutEffect, useMemo, useRef, useState, useSyncExternalStore } from 'react';

import { prefersMotion, useSbWidth } from '../../ds';
import { PLATE_RUN_MS, type PlateTarget } from '../../model/dumbbellMotion';
import { formatKg } from '../../model/kg';
import { copy } from '../copy';
import { playRun, PlateStore } from './dumbbellPlates';

const words = copy.equipment;

/** The drawing's units, as the mockup's: the middle, the handle's line and the collars' outer faces. */
const WIDTH = 520;
const HEIGHT = 196;
const AXIS = 100;
const LEFT_COLLAR = 189;
const RIGHT_COLLAR = 331;
const GAP = 8;
const SHAFT_END = 112;
/** The labels under the plates: the mockup's line, or two lines where neighbours would run into each other. */
const LABEL_Y = 186;
const LABEL_ROWS = [174, 190] as const;
/** About one character's width at 12 px, and the space between two labels. */
const CHAR_WIDTH = 7;
const LABEL_SPACE = 4;
/** The phone's drawing (and a cropped one) is the middle 320 units, so it comes out at the mockup's size. */
const PHONE_EDGE = 100;
/** The shaft reaches this far past the outermost plate: the device's end collar's offset (mockup). */
const COLLAR_OFFSET = 24;
/** The sleeves' lines start under the inner collars, so a line that stretches never shows its inner end. */
const LEFT_INNER = 196;
/** The grip between the inner collars, and its bracket's line and label under it. */
const GRIP_START = 200;
const GRIP_END = 320;
const HANDLE_BRACKET_Y = 124;
const HANDLE_LABEL_Y = 140;
const RIGHT_INNER = WIDTH - LEFT_INNER;

const line = (fill: string) => ({ className: `${fill} stroke-sb-on-surface`, strokeWidth: 1 });

/** A height per label of one side, from the grip outwards: each takes the first line with room for it. */
function labelHeights(labels: { center: number; text: string }[]): number[] {
  const last: ({ center: number; text: string } | undefined)[] = [];
  const rows = labels.map((label) => {
    const free = LABEL_ROWS.findIndex((_, row) => {
      const before = last[row];
      if (before === undefined) return true;
      const needed = ((before.text.length + label.text.length) / 2) * CHAR_WIDTH + LABEL_SPACE;
      return Math.abs(label.center - before.center) >= needed;
    });
    const row = Math.max(free, 0);
    last[row] = label;
    return row;
  });
  return rows.some((row) => row > 0) ? rows.map((row) => LABEL_ROWS[row]!) : rows.map(() => LABEL_Y);
}

/** Heavier plates are thicker. */
const widthOf = (g: number) => (g >= 2500 ? 16 : g >= 1000 ? 13 : 10);
/** And taller. */
const heightOf = (g: number) => Math.min(120, 50 + 28 * (g / 1000));

/** One side's plates from the grip outwards, on the left side (the right mirrors it). */
function sideTargets(sidePlatesG: number[]): PlateTarget[] {
  let out = 0;
  const side = sidePlatesG.map((weightG) => {
    const w = widthOf(weightG);
    const plate = { weightG, out, w };
    out += w + GAP;
    return plate;
  });
  const heights = labelHeights(side.map((p) => ({ center: p.out + p.w / 2, text: formatKg(p.weightG) })));
  return side.map(({ weightG, out, w }, i) => ({
    weightG,
    isMissing: false,
    x: LEFT_COLLAR - out - w,
    w,
    isNamed: true,
    labelY: heights[i]!,
  }));
}

/** The shaft's end: past the outermost plate, and further out than the mockup's with more than its three plates. */
const shaftEnd = (plates: PlateTarget[]) =>
  Math.min(
    SHAFT_END,
    (plates.length > 0 ? Math.min(...plates.map((p) => p.x)) : SHAFT_END + COLLAR_OFFSET) - COLLAR_OFFSET,
  );

/** More plates than the mockup's three: past the view's edge, the view widens on both sides. */
const edgeOf = (endX: number, phone: boolean) => Math.min(phone ? PHONE_EDGE : 0, endX);

function describe(handleG: number, sidePlatesG: number[]): string {
  const weights = sidePlatesG.map(formatKg);
  const last = weights.pop();
  const list = weights.length === 0 ? (last ?? '') : words.drawingList(weights.join(', '), last!);
  return words.drawing(formatKg(handleG), list);
}

export interface DumbbellDrawingProps {
  handleG: number;
  /** One side's plates, heaviest first (nearest the grip). */
  sidePlatesG: number[];
  /**
   * The middle 320 units at every width, as on a phone, so the plates and their 12 px weights come out at the mockup's
   * size in a box as narrow as a layer. @default false: only on a phone
   */
  cropped?: boolean;
}

export function DumbbellDrawing({ handleG, sidePlatesG, cropped = false }: DumbbellDrawingProps) {
  const phone = useSbWidth() === 'phone' || cropped;
  // One side's plates by their weights: a new array of the same weights is the same load.
  const key = sidePlatesG.join(' ');
  const targets = useMemo(() => sideTargets(key === '' ? [] : key.split(' ').map(Number)), [key]);
  const endX = shaftEnd(targets);
  const [store] = useState(() => new PlateStore(COLLAR_OFFSET, targets, endX, edgeOf(endX, phone), phone));
  const view = useSyncExternalStore(store.subscribe, store.getSnapshot);
  const svg = useRef<SVGSVGElement>(null);

  // A new load moves the plates from what is shown (or shows at once with reduced motion); a new width only the view.
  useLayoutEffect(() => {
    store.update(targets, endX, edgeOf(endX, phone), phone, prefersMotion());
  }, [store, targets, endX, phone]);

  // Each run plays once; a new one starts from what the last one shows, so the last one's animations go. Once the
  // run is over and its animations have finished, the plates that came off go.
  // Keyed on the run alone: a new view of the same run (a new width) replays nothing.
  const { run } = view;
  useLayoutEffect(() => {
    const root = svg.current;
    if (!run || !root) return;
    const animations = playRun(
      {
        plates: (id) => [...root.querySelectorAll(`[data-plate="${id}"]`)],
        label: (plate) => plate.querySelector('text'),
        ends: [...root.querySelectorAll('[data-part="shaft-end"]')],
        lines: [...root.querySelectorAll('[data-part="shaft-lines"]')],
      },
      run,
      { leftInner: LEFT_INNER, rightInner: RIGHT_INNER },
    );
    let live = true;
    let timer: ReturnType<typeof setTimeout> | undefined;
    const over = new Promise((resolve) => {
      timer = setTimeout(resolve, Math.max(0, run.startMs + PLATE_RUN_MS - performance.now()));
    });
    void Promise.allSettled([over, ...animations.map((animation) => animation.finished)]).then(
      () => live && store.settle(run),
    );
    return () => {
      live = false;
      clearTimeout(timer);
      for (const animation of animations) if (animation.playState !== 'finished') animation.cancel();
    };
  }, [store, run]);

  const outer = targets.length > 0 ? Math.min(...targets.map((p) => p.x)) : null;
  const edge = view.edge;
  const shaft = view.endX;
  const side = sidePlatesG.reduce((sum, g) => sum + g, 0);
  return (
    <svg
      ref={svg}
      role="img"
      aria-label={describe(handleG, sidePlatesG)}
      viewBox={`${edge} 0 ${WIDTH - 2 * edge} ${HEIGHT}`}
      width="100%"
      className="block max-h-[18rem]"
      data-graphic="dumbbell"
    >
      {outer !== null &&
        [(outer + LEFT_COLLAR) / 2, WIDTH - (outer + LEFT_COLLAR) / 2].map((x) => (
          <text
            key={x}
            x={x}
            y={20}
            textAnchor="middle"
            fontSize={12}
            fontWeight={500}
            letterSpacing={1.7}
            className="fill-sb-description"
          >
            {words.drawingSide((side / 1000).toFixed(2).replace(/0$/, ''))}
          </text>
        ))}
      {outer !== null && (
        <path
          data-part="side-brackets"
          d={`M${outer} 32v-4h${LEFT_COLLAR - outer}v4M${RIGHT_COLLAR} 32v-4h${LEFT_COLLAR - outer}v4`}
          fill="none"
          strokeWidth={1}
          className="stroke-sb-outline"
        />
      )}
      {/* The shaft: each sleeve's lines from under its inner collar out to its end, and the end across. */}
      <path
        data-part="shaft-lines"
        d={`M${shaft} 96H${LEFT_INNER}M${shaft} 104H${LEFT_INNER}`}
        {...line('fill-none')}
      />
      <path
        data-part="shaft-lines"
        d={`M${RIGHT_INNER} 96H${WIDTH - shaft}M${RIGHT_INNER} 104H${WIDTH - shaft}`}
        {...line('fill-none')}
      />
      <path data-part="shaft-end" d={`M${shaft} 96V104`} strokeLinecap="square" {...line('fill-none')} />
      <path data-part="shaft-end" d={`M${WIDTH - shaft} 96V104`} strokeLinecap="square" {...line('fill-none')} />
      <rect x={200} y={93} width={120} height={14} {...line('fill-sb-surface')} />
      <path
        d="M215 93v14M230 93v14M245 93v14M260 93v14M275 93v14M290 93v14M305 93v14"
        strokeWidth={1}
        className="stroke-sb-disabled"
      />
      <rect x={192} y={84} width={8} height={32} {...line('fill-sb-surface')} />
      <rect x={320} y={84} width={8} height={32} {...line('fill-sb-surface')} />
      {view.plates.flatMap((p) =>
        (['left', 'right'] as const).map((at) => {
          const x = at === 'left' ? p.to.x : WIDTH - p.to.x - p.to.w;
          return (
            <g key={`${p.id}@${at}`} data-plate={p.id} opacity={p.to.opa}>
              <rect
                x={x}
                y={AXIS - heightOf(p.plate.weightG) / 2}
                width={p.to.w}
                height={heightOf(p.plate.weightG)}
                strokeWidth={1}
                className="fill-sb-accent stroke-sb-accent-strong"
                style={{ fillOpacity: 'var(--sb-opacity-picture-fill)' }}
              />
              <text
                x={x + p.to.w / 2}
                y={p.to.labelY}
                textAnchor="middle"
                fontSize={12}
                fontWeight={500}
                className="fill-sb-on-surface tabular-nums"
              >
                {formatKg(p.plate.weightG)}
              </text>
            </g>
          );
        }),
      )}
      {/* The handle's bracket: under the grip, from inner collar to inner collar, its ticks pointing up at it, as the
          side brackets point at their plates; its label says what the handle weighs. Clear of the plates, which stay
          outside the collars however they move. */}
      <g data-part="handle-bracket">
        <path
          d={`M${GRIP_START} ${HANDLE_BRACKET_Y - 4}v4h${GRIP_END - GRIP_START}v-4`}
          fill="none"
          strokeWidth={1}
          className="stroke-sb-outline"
        />
        <text
          x={WIDTH / 2}
          y={HANDLE_LABEL_Y}
          textAnchor="middle"
          fontSize={12}
          fontWeight={500}
          letterSpacing={1.7}
          className="fill-sb-description"
        >
          {words.drawingHandleWeight(formatKg(handleG))}
        </text>
      </g>
    </svg>
  );
}
