/** One loaded dumbbell from the side: the port of `WebEquipment.dc.html`'s drawing. */
import { useSbWidth } from '../../ds';
import { formatKg } from '../../model/kg';
import { copy } from '../copy';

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
/** The phone's drawing is the middle 320 units, so it comes out at the mockup's size. */
const PHONE_EDGE = 100;

const line = (fill: string) => ({ className: `${fill} stroke-sb-on-surface`, strokeWidth: 1 });

interface Plate {
  x: number;
  width: number;
  height: number;
  label: string;
  labelY: number;
}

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

/** One side from the grip outwards, mirrored: heavier plates are taller and thicker. */
function plates(sidePlatesG: number[]): Plate[] {
  let out = 0;
  const side = sidePlatesG.map((g) => {
    const kg = g / 1000;
    const width = kg >= 2.5 ? 16 : kg >= 1 ? 13 : 10;
    const plate = { out, width, height: Math.min(120, 50 + 28 * kg), label: formatKg(g) };
    out += width + GAP;
    return plate;
  });
  const heights = labelHeights(side.map((p) => ({ center: p.out + p.width / 2, text: p.label })));
  return side.flatMap(({ out, ...plate }, i) => {
    const size = { ...plate, labelY: heights[i]! };
    return [
      { x: LEFT_COLLAR - out - size.width, ...size },
      { x: RIGHT_COLLAR + out, ...size },
    ];
  });
}

function describe(handleG: number, sidePlatesG: number[]): string {
  const weights = sidePlatesG.map(formatKg);
  const last = weights.pop();
  const list = weights.length === 0 ? (last ?? '') : words.drawingList(weights.join(', '), last!);
  return words.drawing(formatKg(handleG), list);
}

export function DumbbellDrawing({ handleG, sidePlatesG }: { handleG: number; sidePlatesG: number[] }) {
  const phone = useSbWidth() === 'phone';
  const all = plates(sidePlatesG);
  const outer = all.length > 0 ? Math.min(...all.map((p) => p.x)) : null;
  // More plates than the mockup's three: the shaft and, past the view's edge, the view widen on both sides.
  const shaft = Math.min(SHAFT_END, (outer ?? SHAFT_END) - 24);
  const edge = Math.min(phone ? PHONE_EDGE : 0, shaft);
  const side = sidePlatesG.reduce((sum, g) => sum + g, 0);
  return (
    <svg
      role="img"
      aria-label={describe(handleG, sidePlatesG)}
      viewBox={`${edge} 0 ${WIDTH - 2 * edge} ${HEIGHT}`}
      width="100%"
      className="block max-h-[18rem]"
    >
      {outer !== null &&
        [(outer + LEFT_COLLAR) / 2, WIDTH - (outer + LEFT_COLLAR) / 2].map((x) => (
          <text key={x} x={x} y={20} textAnchor="middle" fontSize={12} fontWeight={500} letterSpacing={1.7} className="fill-sb-description">
            {words.drawingSide((side / 1000).toFixed(2).replace(/0$/, ''))}
          </text>
        ))}
      {outer !== null && (
        <path
          d={`M${outer} 32v-4h${LEFT_COLLAR - outer}v4M${RIGHT_COLLAR} 32v-4h${LEFT_COLLAR - outer}v4`}
          fill="none"
          strokeWidth={1}
          className="stroke-sb-outline"
        />
      )}
      <rect x={shaft} y={96} width={WIDTH - 2 * shaft} height={8} {...line('fill-none')} />
      <rect x={200} y={93} width={120} height={14} {...line('fill-sb-surface')} />
      <path
        d="M215 93v14M230 93v14M245 93v14M260 93v14M275 93v14M290 93v14M305 93v14"
        strokeWidth={1}
        className="stroke-sb-disabled"
      />
      <rect x={192} y={84} width={8} height={32} {...line('fill-sb-surface')} />
      <rect x={320} y={84} width={8} height={32} {...line('fill-sb-surface')} />
      {all.map((p) => (
        <g key={p.x}>
          <rect
            x={p.x}
            y={AXIS - p.height / 2}
            width={p.width}
            height={p.height}
            strokeWidth={1}
            className="fill-sb-accent stroke-sb-accent-strong"
            style={{ fillOpacity: 'var(--sb-opacity-picture-fill)' }}
          />
          <text x={p.x + p.width / 2} y={p.labelY} textAnchor="middle" fontSize={12} fontWeight={500} className="fill-sb-on-surface tabular-nums">
            {p.label}
          </text>
        </g>
      ))}
      <text x={260} y={132} textAnchor="middle" fontSize={12} fontWeight={500} letterSpacing={1.7} className="fill-sb-description">
        {words.drawingHandle}
      </text>
    </svg>
  );
}
