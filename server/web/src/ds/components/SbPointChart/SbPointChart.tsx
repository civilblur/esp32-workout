import {
  useId,
  useMemo,
  type CSSProperties,
  type HTMLAttributes,
  type KeyboardEvent,
  type MouseEvent,
  type Ref,
} from 'react';
import { ChartTable } from '../../foundation/chart/ChartTable';
import { ChartTooltip } from '../../foundation/chart/ChartTooltip';
import { formatValue } from '../../foundation/chart/format';
import { useChartCursor } from '../../foundation/chart/useChartCursor';
import { useElementWidth } from '../../foundation/chart/useElementWidth';
import { cx } from '../../foundation/cx';
import { CHART_ENTER_MS, useSbEntering } from '../../foundation/motion';
import { useSbMessages } from '../../foundation/SbProvider';
import { SbBox } from '../SbBox';
import { SbText } from '../SbText';
import { formatDay, formatWeekday, monthTicks, niceTicks, placeLabels, scaleX, thinTicks, weekTicks } from './layout';
import './SbPointChart.css';

export interface SbChartPoint {
  /** Tells the points apart; what `onPointSelect` gets. */
  key: string;
  /** `YYYY-MM-DD`. */
  day: string;
  value: number;
  /** The small text over the point (`×8`). @default undefined */
  valueLabel?: string;
  /** The page's own reading of the point (`57.5 KG × 7`), in place of the value, unit and `valueLabel` in the tooltip,
   * name and table. @default undefined */
  valueText?: string;
  /** The same for the date (`OCT 2026`, where a point stands for a month). @default undefined */
  dayText?: string;
  /** A new best: filled. @default false */
  marked?: boolean;
  /** This week: in the accent. @default false */
  current?: boolean;
  /** The page's own line about the point (`Routine B, variant B2`): tooltip, name and table. @default undefined */
  detail?: string;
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
  /** `sm`: the line in a card. `lg`: with the unit, y ticks and value labels. */
  size: 'sm' | 'lg';
  /** A value as text. @default at most two decimals */
  yFormat?: (value: number) => string;
  /** The selected point's key. @default null */
  selectedKey?: string | null;
  /** A point was picked, or (`null`) put down again; with it, points are buttons. @default undefined */
  onPointSelect?: (key: string | null) => void;
  /**
   * `false`: only a picture named by `label` (no focus, pointer handlers, tooltip or table), in `span`s, so it can sit
   * inside a card that is one button. @default true
   */
  interactive?: boolean;
  /** No built-in tooltip, where the page shows the point's facts itself. @default false */
  tooltipHidden?: boolean;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

// WebStats: the plot's height, the room left of it for y labels, above it for the unit and value labels, and under it
// for the months; a point's radius. All px.
const SIZES = {
  sm: { plot: 48, left: 4, top: 8, radius: 3.25 },
  lg: { plot: 240, left: 32, top: 32, radius: 4 },
} as const;
/** The room one character of a y or month label may take, and the air beside it. */
const CHARACTER = 8;
const LABEL_AIR = 4;
const RIGHT = 8;
const AXIS = 24;
/** The closest two month names or two value labels may stand. */
const MONTH_GAP = 48;
const VALUE_GAP = 28;
const Y_TICKS = 4;

type ChartMessages = ReturnType<typeof useSbMessages>['chart'];

/** What is said about a point besides its day and value. */
const pointNotes = (point: SbChartPoint, messages: ChartMessages): string[] =>
  // A `valueText` says what the label would.
  [point.valueText === undefined && point.valueLabel, point.marked && messages.newBest, point.current && messages.thisWeek, point.detail].filter(
    (note): note is string => Boolean(note),
  );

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
  interactive = true,
  tooltipHidden = false,
  className,
  ...rest
}: SbPointChartProps) {
  const messages = useSbMessages().chart;
  const gradientId = useId();
  const { ref: plotRef, width } = useElementWidth();
  const selected = points.findIndex((point) => point.key === selectedKey);
  const { active, hover, restore, markProps } = useChartCursor(points.length, selected);
  const entering = useSbEntering(CHART_ENTER_MS);
  const lg = size === 'lg';
  const { plot, top, radius } = SIZES[size];
  const base = top + plot;

  // A fifth of the range above and below, never under zero for values that are not.
  const lowest = Math.min(...points.map((point) => point.value));
  const highest = Math.max(...points.map((point) => point.value));
  const pad = (highest - lowest) * 0.2 || 1;
  const low = lowest >= 0 ? Math.max(0, lowest - pad) : lowest - pad;
  const high = highest + pad;
  const yTicks = lg && points.length > 0 ? niceTicks(low, high, Y_TICKS) : [];
  // Wider than the mockup's 32 px once the values are long (volume).
  const longest = Math.max(0, ...yTicks.map((tick) => yFormat(tick).length));
  const left = lg ? Math.max(SIZES.lg.left, longest * CHARACTER + LABEL_AIR) : SIZES.sm.left;
  const inner = Math.max(0, width - left - RIGHT);
  const yOf = (value: number) => base - ((value - low) / (high - low)) * plot;
  const xs = points.map((point) => left + scaleX(point.day, first, last, inner));
  const line = points.map((point, i) => `${xs[i]},${yOf(point.value)}`).join(' ');
  // How far along the plot a point is (0 to 1), for the entrance: it shows when the line reaches it.
  const along = (i: number) => (inner > 0 ? (xs[i]! - left) / inner : 0);
  const motion = (style: Record<string, number>) => (entering ? (style as CSSProperties) : undefined);
  // Points closer than their own size shrink, so ten years still read as a line.
  const dense = points.length > 1 && inner / (points.length - 1) < radius * 2;
  // A range with fewer than two month starts (4W) is told by its weeks instead.
  const monthly = monthTicks(first, last, messages.months);
  const axis =
    monthly.length < 2
      ? weekTicks(first, last, inner, MONTH_GAP, messages.months)
      : thinTicks(monthly, inner, MONTH_GAP);
  // A label that would run past the right edge is left out, its grid line kept (390 px: no "202"); the only year
  // label never is.
  const ticks = placeLabels(
    axis.map((tick) => ({ ...tick, x: left + scaleX(tick.day, first, last, inner) })),
    width,
    CHARACTER,
    LABEL_AIR,
  );

  // Value labels from the newest backwards, skipping those that would touch.
  const labelled = new Set<number>();
  let lastLabelAt = Infinity;
  for (let i = points.length - 1; lg && i >= 0; i--) {
    if (points[i]!.valueLabel === undefined || lastLabelAt - xs[i]! < VALUE_GAP) continue;
    labelled.add(i);
    lastLabelAt = xs[i]!;
  }

  const valueText = (point: SbChartPoint) => point.valueText ?? `${yFormat(point.value)} ${unit}`;
  const dayText = (point: SbChartPoint) => point.dayText ?? formatDay(point.day, messages.months);
  const rows = useMemo(
    () =>
      points.map((point) => [
        point.dayText ?? formatDay(point.day, messages.months),
        point.valueText ?? `${yFormat(point.value)} ${unit}`,
        pointNotes(point, messages).join(', '),
      ]),
    [points, unit, yFormat, messages],
  );

  const selectable = interactive && onPointSelect !== undefined;

  function select(i: number) {
    restore();
    onPointSelect?.(i === selected ? null : points[i]!.key);
  }

  function nearest(event: MouseEvent<SVGSVGElement>): number {
    const x = event.clientX - event.currentTarget.getBoundingClientRect().left;
    return xs.reduce((best, at, i) => (Math.abs(at - x) < Math.abs(xs[best]! - x) ? i : best), 0);
  }

  function onMarkKeyDown(event: KeyboardEvent, i: number) {
    markProps(i).onKeyDown(event);
    if (event.key === 'Escape') onPointSelect?.(null);
    if (selectable && (event.key === 'Enter' || event.key === ' ')) {
      event.preventDefault();
      select(i);
    }
  }

  const Root = interactive ? 'div' : 'span';
  const root = {
    ...rest,
    as: Root,
    className: cx('sb-chart', className),
    'data-component': 'SbPointChart',
    'data-size': size,
    'data-entering': entering || undefined,
  } as const;
  if (points.length === 0) {
    return (
      <SbBox {...root}>
        <SbText as={interactive ? 'p' : 'span'} variant="body" tone="description">
          {messages.noData}
        </SbText>
      </SbBox>
    );
  }

  const shown = interactive ? points[active] : undefined;
  const Plot = Root;

  return (
    <SbBox {...root}>
      <Plot ref={plotRef} className="sb-chart-plot" {...(interactive && { role: 'group', 'aria-label': label })}>
        <svg
          height={base + AXIS}
          {...(interactive
            ? {
                onPointerMove: (event: MouseEvent<SVGSVGElement>) => hover(nearest(event)),
                onPointerLeave: () => hover(-1),
              }
            : { role: 'img', 'aria-label': label })}
          onClick={selectable ? (event) => select(nearest(event)) : undefined}
        >
          {width > 0 && (
            <>
              <g aria-hidden="true">
                <defs>
                  <linearGradient id={gradientId} gradientUnits="userSpaceOnUse" x1="0" y1={top} x2="0" y2={base}>
                    <stop offset="0" data-part="area-start" />
                    <stop offset="1" data-part="area-end" />
                  </linearGradient>
                </defs>
                {lg && (
                  <>
                    <text className="sb-chart-text" x={0} y={12}>
                      {unit}
                    </text>
                    {yTicks.map((tick) => (
                      <g key={tick}>
                        <line data-part="grid" x1={left} x2={left + inner} y1={yOf(tick)} y2={yOf(tick)} />
                        <text className="sb-chart-text" x={left - 8} y={yOf(tick) + 4} textAnchor="end">
                          {yFormat(tick)}
                        </text>
                      </g>
                    ))}
                  </>
                )}
                <polygon
                  data-part="area"
                  points={`${xs[0]},${base} ${line} ${xs.at(-1)},${base}`}
                  fill={`url(#${gradientId})`}
                />
                {ticks.map((tick) => (
                  <g key={tick.day}>
                    <line data-part="grid" x1={tick.x} x2={tick.x} y1={top} y2={base} />
                    {tick.textX !== null && (
                      <text className="sb-chart-text" x={tick.textX} y={base + 20}>
                        {tick.label}
                      </text>
                    )}
                  </g>
                ))}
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
                    data-part="value"
                    style={motion({ '--sb-chart-along': along(i) })}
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
                    {...(interactive && {
                      ...markProps(i),
                      className: 'sb-chart-mark',
                      role: selectable ? 'button' : 'img',
                      'aria-pressed': selectable ? i === selected : undefined,
                      'aria-label': [
                        dayText(point),
                        valueText(point),
                        ...pointNotes(point, messages),
                      ].join(', '),
                      onKeyDown: (event: KeyboardEvent) => onMarkKeyDown(event, i),
                    })}
                    data-key={point.key}
                    data-marked={point.marked || undefined}
                    data-current={point.current || undefined}
                    cx={xs[i]}
                    cy={yOf(point.value)}
                    r={r}
                    style={motion({ '--sb-chart-along': along(i) })}
                    onClick={
                      selectable
                        ? (event) => {
                            // A screen reader's click has no place: the point clicked is the one picked, not the
                            // nearest.
                            event.stopPropagation();
                            select(i);
                          }
                        : undefined
                    }
                  />
                );
              })}
            </>
          )}
        </svg>
      </Plot>
      {shown && !tooltipHidden && width > 0 && (
        <ChartTooltip
          x={xs[active]!}
          y={lg ? yOf(shown.value) + 16 : base + AXIS}
          chartWidth={width}
          title={shown.dayText ?? formatWeekday(shown.day, first.slice(0, 4) !== last.slice(0, 4), messages)}
          value={valueText(shown)}
          notes={pointNotes(shown, messages)}
        />
      )}
      {interactive && (
        <ChartTable caption={label} headers={[messages.date, messages.value, messages.note]} rows={rows} />
      )}
    </SbBox>
  );
}
