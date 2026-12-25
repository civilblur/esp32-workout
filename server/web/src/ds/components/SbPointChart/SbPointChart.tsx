import { useId, useMemo, type HTMLAttributes, type KeyboardEvent, type MouseEvent, type Ref } from 'react';
import { ChartTable } from '../../foundation/chart/ChartTable';
import { ChartTooltip } from '../../foundation/chart/ChartTooltip';
import { formatValue } from '../../foundation/chart/format';
import { useChartCursor } from '../../foundation/chart/useChartCursor';
import { useElementWidth } from '../../foundation/chart/useElementWidth';
import { cx } from '../../foundation/cx';
import { useSbMessages } from '../../foundation/SbProvider';
import { SbBox } from '../SbBox';
import { SbText } from '../SbText';
import { formatDay, monthTicks, niceTicks, scaleX, thinTicks } from './layout';
import './SbPointChart.css';

export interface SbChartPoint {
  /** Tells the points apart; what `onPointSelect` gets. */
  key: string;
  /** `YYYY-MM-DD`. */
  day: string;
  value: number;
  /** The small text over the point (`×8`). @default undefined */
  valueLabel?: string;
  /** A new best: filled. @default false */
  marked?: boolean;
  /** This week: in the accent. @default false */
  current?: boolean;
}

export interface SbPointChartProps extends Omit<HTMLAttributes<HTMLDivElement>, 'children' | 'onSelect'> {
  /** The chart's name and summary, read out. */
  label: string;
  /** The points, oldest first. */
  points: SbChartPoint[];
  /** The axis's first day, `YYYY-MM-DD`. */
  first: string;
  /** The axis's last day. */
  last: string;
  /** The values' unit (`KG`). */
  unit: string;
  /** `sm`: the line in a card. `lg`: with y ticks, value labels and the area under the line. */
  size: 'sm' | 'lg';
  /** A value as text. @default at most two decimals */
  yFormat?: (value: number) => string;
  /** The selected point's key. @default null */
  selectedKey?: string | null;
  /** A point was picked, or (`null`) put down again; with it, points are buttons. @default undefined */
  onPointSelect?: (key: string | null) => void;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

// WebStats: the plot's height, the room left of it for y labels, above it for the unit and value labels, and under it
// for the months; a point's radius. All px.
const SIZES = {
  sm: { plot: 48, left: 4, top: 8, radius: 3.25 },
  lg: { plot: 240, left: 32, top: 32, radius: 4 },
} as const;
const RIGHT = 8;
const AXIS = 24;
/** The closest two month names or two value labels may stand. */
const MONTH_GAP = 48;
const VALUE_GAP = 28;
const Y_TICKS = 4;

/** A line through points placed by date (WebStats). */
export function SbPointChart({
  label,
  points,
  first,
  last,
  unit,
  size,
  yFormat = formatValue,
  selectedKey = null,
  onPointSelect,
  className,
  ...rest
}: SbPointChartProps) {
  const messages = useSbMessages().chart;
  const gradientId = useId();
  const { ref: plotRef, width } = useElementWidth();
  const selected = points.findIndex((point) => point.key === selectedKey);
  const { active, hover, markProps } = useChartCursor(points.length, selected);
  const lg = size === 'lg';
  const { plot, left, top, radius } = SIZES[size];
  const inner = Math.max(0, width - left - RIGHT);
  const base = top + plot;

  // A fifth of the range above and below, never under zero for values that are not.
  const lowest = Math.min(...points.map((point) => point.value));
  const highest = Math.max(...points.map((point) => point.value));
  const pad = (highest - lowest) * 0.2 || 1;
  const low = lowest >= 0 ? Math.max(0, lowest - pad) : lowest - pad;
  const high = highest + pad;
  const yOf = (value: number) => base - ((value - low) / (high - low)) * plot;
  const xs = points.map((point) => left + scaleX(point.day, first, last, inner));
  const line = points.map((point, i) => `${xs[i]},${yOf(point.value)}`).join(' ');
  // Points closer than their own size shrink, so ten years still read as a line.
  const dense = points.length > 1 && inner / (points.length - 1) < radius * 2;
  const ticks = thinTicks(monthTicks(first, last, messages.months), inner, MONTH_GAP);

  // Value labels from the newest backwards, skipping those that would touch.
  const labelled = new Set<number>();
  let lastLabelAt = Infinity;
  for (let i = points.length - 1; lg && i >= 0; i--) {
    if (points[i]!.valueLabel === undefined || lastLabelAt - xs[i]! < VALUE_GAP) continue;
    labelled.add(i);
    lastLabelAt = xs[i]!;
  }

  const valueText = (point: SbChartPoint) => `${yFormat(point.value)} ${unit}`;
  const notes = (point: SbChartPoint) =>
    [point.valueLabel, point.marked && messages.newBest, point.current && messages.thisWeek].filter(
      (note): note is string => Boolean(note),
    );
  const rows = useMemo(
    () =>
      points.map((point) => [
        formatDay(point.day, messages.months),
        `${yFormat(point.value)} ${unit}`,
        [point.valueLabel, point.marked && messages.newBest, point.current && messages.thisWeek]
          .filter(Boolean)
          .join(', '),
      ]),
    [points, unit, yFormat, messages],
  );

  const select = (i: number) => onPointSelect?.(i === selected ? null : points[i]!.key);

  function nearest(event: MouseEvent<SVGSVGElement>): number {
    const x = event.clientX - event.currentTarget.getBoundingClientRect().left;
    return xs.reduce((best, at, i) => (Math.abs(at - x) < Math.abs(xs[best]! - x) ? i : best), 0);
  }

  function onMarkKeyDown(event: KeyboardEvent, i: number) {
    markProps(i).onKeyDown(event);
    if (event.key === 'Escape') onPointSelect?.(null);
    if (onPointSelect && (event.key === 'Enter' || event.key === ' ')) {
      event.preventDefault();
      select(i);
    }
  }

  const root = { ...rest, className: cx('sb-chart', className), 'data-component': 'SbPointChart', 'data-size': size };
  if (points.length === 0) {
    return (
      <SbBox {...root}>
        <SbText as="p" variant="body" tone="description">
          {messages.noData}
        </SbText>
      </SbBox>
    );
  }

  const shown = points[active];

  return (
    <SbBox {...root}>
      <div ref={plotRef} role="group" aria-label={label}>
        <svg
          height={base + AXIS}
          onPointerMove={(event) => hover(nearest(event))}
          onPointerLeave={() => hover(-1)}
          onClick={(event) => select(nearest(event))}
        >
          {width > 0 && (
            <>
              <g aria-hidden="true">
                {lg && (
                  <>
                    <defs>
                      <linearGradient id={gradientId} gradientUnits="userSpaceOnUse" x1="0" y1={top} x2="0" y2={base}>
                        <stop offset="0" data-part="area-start" />
                        <stop offset="1" data-part="area-end" />
                      </linearGradient>
                    </defs>
                    <text className="sb-chart-text" x={0} y={12}>
                      {unit}
                    </text>
                    {niceTicks(low, high, Y_TICKS).map((tick) => (
                      <g key={tick}>
                        <line data-part="grid" x1={left} x2={left + inner} y1={yOf(tick)} y2={yOf(tick)} />
                        <text className="sb-chart-text" x={left - 8} y={yOf(tick) + 4} textAnchor="end">
                          {yFormat(tick)}
                        </text>
                      </g>
                    ))}
                    <polygon
                      data-part="area"
                      points={`${xs[0]},${base} ${line} ${xs.at(-1)},${base}`}
                      fill={`url(#${gradientId})`}
                    />
                  </>
                )}
                {ticks.map((tick) => {
                  const x = left + scaleX(tick.day, first, last, inner);
                  return (
                    <g key={tick.day}>
                      <line data-part="grid" x1={x} x2={x} y1={top} y2={base} />
                      <text className="sb-chart-text" x={x + 4} y={base + 20}>
                        {tick.label}
                      </text>
                    </g>
                  );
                })}
                <line data-part="baseline" x1={left} x2={left + inner} y1={base} y2={base} />
                {shown && <line data-part="cursor" x1={xs[active]} x2={xs[active]} y1={top} y2={base} />}
                <polyline data-part="line" points={line} />
                {[...labelled].map((i) => (
                  <text
                    key={points[i]!.key}
                    className="sb-chart-text"
                    x={xs[i]}
                    y={yOf(points[i]!.value) - 12}
                    textAnchor="middle"
                  >
                    {points[i]!.valueLabel}
                  </text>
                ))}
              </g>
              {points.map((point, i) => {
                const emphasised = point.marked || point.current;
                const r = i === active ? radius + 2 : dense && !emphasised ? 2 : radius;
                return (
                  <circle
                    key={point.key}
                    {...markProps(i)}
                    className="sb-chart-mark"
                    data-key={point.key}
                    data-marked={point.marked || undefined}
                    data-current={point.current || undefined}
                    cx={xs[i]}
                    cy={yOf(point.value)}
                    r={r}
                    role={onPointSelect ? 'button' : 'img'}
                    aria-pressed={onPointSelect ? i === selected : undefined}
                    aria-label={[formatDay(point.day, messages.months), valueText(point), ...notes(point)].join(', ')}
                    onKeyDown={(event) => onMarkKeyDown(event, i)}
                    onClick={(event) => {
                      // A screen reader's click has no place: the point clicked is the one picked, not the nearest.
                      event.stopPropagation();
                      select(i);
                    }}
                  />
                );
              })}
            </>
          )}
        </svg>
      </div>
      {shown && width > 0 && (
        <ChartTooltip
          x={xs[active]!}
          y={lg ? yOf(shown.value) + 16 : base + AXIS}
          chartWidth={width}
          title={formatDay(shown.day, messages.months)}
          value={valueText(shown)}
          notes={notes(shown)}
        />
      )}
      <ChartTable caption={label} headers={[messages.date, messages.value, messages.note]} rows={rows} />
    </SbBox>
  );
}
