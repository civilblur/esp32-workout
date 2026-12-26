import { useEffect, useMemo, type CSSProperties, type HTMLAttributes, type Ref } from 'react';
import { ChartTable } from '../../foundation/chart/ChartTable';
import { ChartTooltip } from '../../foundation/chart/ChartTooltip';
import { useChartCursor } from '../../foundation/chart/useChartCursor';
import { useElementWidth } from '../../foundation/chart/useElementWidth';
import { cx } from '../../foundation/cx';
import { CHART_ENTER_MS, useSbEntering, WAVE_COLUMNS } from '../../foundation/motion';
import { useSbMessages } from '../../foundation/SbProvider';
import { SbBox } from '../SbBox';
import { formatDay, groupWeeksByMonth } from '../SbPointChart/layout';
import { SbText } from '../SbText';
import './SbHeatMap.css';

export interface SbHeatWeek {
  /** The week's Monday, `YYYY-MM-DD`. */
  start: string;
  /** Trained or not, 7 days, Monday first. */
  days: boolean[];
  /** This week: its days are in the accent. @default false */
  current?: boolean;
  /** The week's target was met. */
  fulfilled: boolean;
  /** The first day, 0 to 6, that has not come yet; it and the rest stay blank. @default 7 */
  futureFrom?: number;
}

export interface SbHeatMapProps extends Omit<HTMLAttributes<HTMLDivElement>, 'children'> {
  /** The chart's name and summary, read out. */
  label: string;
  /** The weeks, oldest first. */
  weeks: SbHeatWeek[];
  /** How many of the newest weeks are shown, for a caption that names them. @default undefined */
  onShownWeeksChange?: (count: number) => void;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

// DESIGN-LANGUAGE "Heat map", in px: squares never scale; a narrow chart shows fewer weeks.
const SQUARE = 12;
const PITCH = SQUARE + 4;
const MONTH_GAP = 24;
/** A month is at least as wide as its name. */
const MONTH_MIN = 32;
/** The M/W/F column and its gap. */
const ROW_LABELS = 32;
const MONTH_LABELS = 20;
const HEIGHT = MONTH_LABELS + 6 * PITCH + SQUARE;
const LABELLED_ROWS = [0, 2, 4];

const monthWidth = (weeks: number) => Math.max(MONTH_MIN, weeks * PITCH - (PITCH - SQUARE));

/** The narrowest chart that shows all of `weeks` (oldest first), in px: for a layout that gives it that much. */
export function heatMapWidth(weeks: SbHeatWeek[]): number {
  const groups = groupWeeksByMonth(weeks);
  const months = groups.reduce((sum, group) => sum + monthWidth(group.weeks.length), 0);
  return ROW_LABELS + months + MONTH_GAP * Math.max(0, groups.length - 1);
}

/** The newest weeks that fit `width`, grouped by month, each with its x. */
function layOut(weeks: SbHeatWeek[], width: number, months: readonly string[]) {
  let from = weeks.length;
  let used = ROW_LABELS - MONTH_GAP;
  let count = 0;
  let month = '';
  while (from > 0) {
    const key = weeks[from - 1]!.start.slice(0, 7);
    const grown =
      key === month ? used - monthWidth(count) + monthWidth(count + 1) : used + MONTH_GAP + monthWidth(1);
    if (grown > width) break;
    count = key === month ? count + 1 : 1;
    month = key;
    used = grown;
    from--;
  }

  let x = ROW_LABELS;
  let index = from;
  return groupWeeksByMonth(weeks.slice(from), months).map((group) => {
    const at = x;
    x += monthWidth(group.weeks.length) + MONTH_GAP;
    return {
      key: group.weeks[0]!.start,
      label: group.label,
      x: at,
      weeks: group.weeks.map((week, i) => ({ week, x: at + i * PITCH, index: index++ - from })),
    };
  });
}

type ChartMessages = ReturnType<typeof useSbMessages>['chart'];

const trainedDays = (week: SbHeatWeek, messages: ChartMessages) =>
  messages.weekdays.filter((_, day) => week.days[day]).join(', ') || messages.none;

const targetText = (week: SbHeatWeek, messages: ChartMessages) =>
  week.fulfilled ? messages.targetMet : messages.targetMissed;

/**
 * Training days as squares, a column a week, grouped by month. When it appears its squares fill in one quick wave,
 * oldest first, top to bottom (with motion on).
 */
export function SbHeatMap({ label, weeks, onShownWeeksChange, className, ...rest }: SbHeatMapProps) {
  const messages = useSbMessages().chart;
  const { ref: plotRef, width } = useElementWidth();
  const groups = useMemo(() => layOut(weeks, width, messages.months), [weeks, width, messages]);
  const shown = useMemo(() => groups.flatMap((group) => group.weeks), [groups]);
  const { active, hover, markProps } = useChartCursor(shown.length);
  const entering = useSbEntering(CHART_ENTER_MS);

  useEffect(() => {
    if (width > 0) onShownWeeksChange?.(shown.length);
  }, [shown.length, width, onShownWeeksChange]);

  const title = (week: SbHeatWeek) => messages.weekOf(formatDay(week.start, messages.months));
  const rows = useMemo(
    () =>
      weeks.map((week) => [
        formatDay(week.start, messages.months),
        trainedDays(week, messages),
        targetText(week, messages),
      ]),
    [weeks, messages],
  );

  const root = {
    ...rest,
    className: cx('sb-chart', className),
    'data-component': 'SbHeatMap',
    'data-entering': entering || undefined,
  };
  if (weeks.length === 0) {
    return (
      <SbBox {...root}>
        <SbText as="p" variant="body" tone="description">
          {messages.noData}
        </SbText>
      </SbBox>
    );
  }

  const looked = shown[active];

  return (
    <SbBox {...root}>
      <div ref={plotRef} role="group" aria-label={label}>
        <svg height={HEIGHT}>
          {width > 0 && (
            <g aria-hidden="true">
              {LABELLED_ROWS.map((day) => (
                <text key={day} className="sb-chart-text" x={0} y={MONTH_LABELS + day * PITCH + 10}>
                  {messages.weekdays[day]![0]}
                </text>
              ))}
              {groups.map((group) => (
                <text key={group.key} className="sb-chart-text" x={group.x} y={12}>
                  {group.label}
                </text>
              ))}
            </g>
          )}
          {shown.map(({ week, x, index }) => (
            <g
              key={week.start}
              {...markProps(index)}
              className="sb-chart-mark"
              data-week={week.start}
              data-active={index === active || undefined}
              role="img"
              aria-label={`${title(week)}: ${[trainedDays(week, messages), targetText(week, messages), week.current && messages.thisWeek]
                .filter(Boolean)
                .join(', ')}`}
              onPointerEnter={() => hover(index)}
              onPointerLeave={() => hover(-1)}
            >
              {/* The hit area: the column and half the gap on each side. */}
              <rect data-part="hit" x={x - 2} y={MONTH_LABELS - 2} width={PITCH} height={HEIGHT - MONTH_LABELS + 4} />
              {week.days.slice(0, week.futureFrom ?? 7).map((done, day) => (
                <rect
                  key={day}
                  data-state={done ? (week.current ? 'current' : 'done') : 'empty'}
                  x={x}
                  y={MONTH_LABELS + day * PITCH}
                  width={SQUARE}
                  height={SQUARE}
                  style={entering ? ({ '--sb-chart-wave': Math.min(index, WAVE_COLUMNS) + day } as CSSProperties) : undefined}
                />
              ))}
            </g>
          ))}
        </svg>
      </div>
      {looked && (
        <ChartTooltip
          x={looked.x + SQUARE / 2}
          chartWidth={width}
          title={title(looked.week)}
          value={trainedDays(looked.week, messages)}
          notes={[looked.week.current && messages.thisWeek, targetText(looked.week, messages)].filter(
            (note): note is string => Boolean(note),
          )}
        />
      )}
      <ChartTable caption={label} headers={[messages.week, messages.trainingDays, messages.target]} rows={rows} />
    </SbBox>
  );
}
