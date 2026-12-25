import { useId, useMemo, type CSSProperties, type HTMLAttributes, type Ref } from 'react';
import { ChartTable } from '../../foundation/chart/ChartTable';
import { ChartTooltip } from '../../foundation/chart/ChartTooltip';
import { formatValue } from '../../foundation/chart/format';
import { useChartCursor } from '../../foundation/chart/useChartCursor';
import { useElementWidth } from '../../foundation/chart/useElementWidth';
import { cx } from '../../foundation/cx';
import { CHART_ENTER_MS, useSbEntering, WAVE_COLUMNS } from '../../foundation/motion';
import { useSbMessages } from '../../foundation/SbProvider';
import type { SbGroupKey } from '../../tokens/source';
import { SbBox } from '../SbBox';
import { formatDay } from '../SbPointChart/layout';
import { SbText } from '../SbText';
import './SbBars.css';

export interface SbBarItem {
  /** Tells the bars apart; without a `label` it names the bar too, a `YYYY-MM-DD` key as a date. */
  key: string;
  /** The bar's name (`W51`). @default the key */
  label?: string;
  main: number;
  /** Stacked on `main` at half strength. @default 0 */
  helping?: number;
  /** The bar the card's number is about: a band behind it. @default false */
  current?: boolean;
}

export interface SbBarsProps extends Omit<HTMLAttributes<HTMLDivElement>, 'children'> {
  /** The chart's name and summary, read out; says which group the colour stands for. */
  label: string;
  /** The bars, oldest first. */
  bars: SbBarItem[];
  /** Drawn as a dashed line. @default undefined */
  average?: number;
  /** The value of a full-height bar; rows that share it compare. */
  max: number;
  /** The muscle group whose colour the bars take. @default neutral */
  colorGroup?: SbGroupKey;
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

// WebStats, in px: the row's height, a group's bar and the all-groups bar.
const HEIGHT = 32;
const GROUP_BAR = 6;
const TOTAL_BAR = 12;

const barName = (bar: SbBarItem, months: readonly string[]): string =>
  bar.label ?? (/^\d{4}-\d{2}-\d{2}$/.test(bar.key) ? formatDay(bar.key, months) : bar.key);

/** A row of small bars, one a week (WebStats' muscle groups). When it appears its bars grow from the baseline in a
 * quick wave, oldest first (with motion on). */
export function SbBars({ label, bars, average, max, colorGroup, className, style, ...rest }: SbBarsProps) {
  const messages = useSbMessages().chart;
  const gradientId = useId();
  const averageId = useId();
  const { ref: plotRef, width } = useElementWidth();
  const { active, hover, markProps } = useChartCursor(bars.length);
  const entering = useSbEntering(CHART_ENTER_MS);

  const slot = width / bars.length;
  // Never wider than its slot less a 2 px gap, never under 1 px.
  const barWidth = Math.max(1, Math.min(colorGroup ? GROUP_BAR : TOTAL_BAR, slot - 2));
  const tall = (value: number) => (max > 0 ? Math.min(1, value / max) * HEIGHT : 0);
  const notes = (bar: SbBarItem) =>
    [bar.helping ? messages.helpingValue(formatValue(bar.helping)) : '', bar.current ? messages.highlighted : ''].filter(
      Boolean,
    );
  const averageText = average === undefined ? undefined : messages.average(formatValue(average));
  const rows = useMemo(
    () =>
      bars.map((bar) => [
        barName(bar, messages.months),
        formatValue(bar.main),
        formatValue(bar.helping ?? 0),
        bar.current ? messages.highlighted : '',
      ]),
    [bars, messages],
  );

  const root = {
    ...rest,
    className: cx('sb-chart', className),
    // The series colour is the caller's group, one of twelve tokens.
    style: colorGroup ? ({ ...style, '--sb-chart-series': `var(--sb-color-group-${colorGroup})` } as CSSProperties) : style,
    'data-component': 'SbBars',
    'data-entering': entering || undefined,
  };
  if (bars.length === 0) {
    return (
      <SbBox {...root}>
        <SbText as="p" variant="body" tone="description">
          {messages.noData}
        </SbText>
      </SbBox>
    );
  }

  const looked = bars[active];

  return (
    <SbBox {...root}>
      <div ref={plotRef} role="group" aria-label={label} aria-describedby={averageText && averageId}>
        <svg height={HEIGHT + 1}>
          <defs>
            <linearGradient id={gradientId} x1="0" y1="0" x2="0" y2="1">
              <stop offset="0" data-part="fill-start" />
              <stop offset="1" data-part="fill-end" />
            </linearGradient>
          </defs>
          {width > 0 &&
            bars.map((bar, i) => {
              const x = i * slot + (slot - barWidth) / 2;
              const main = tall(bar.main);
              const helping = Math.min(tall(bar.helping ?? 0), HEIGHT - main);
              return (
                <g
                  key={bar.key}
                  {...markProps(i)}
                  className="sb-chart-mark"
                  data-key={bar.key}
                  data-active={i === active || undefined}
                  style={entering ? ({ '--sb-chart-wave': Math.min(i, WAVE_COLUMNS) } as CSSProperties) : undefined}
                  role="img"
                  aria-label={`${barName(bar, messages.months)}: ${[formatValue(bar.main), ...notes(bar)].join(', ')}`}
                  onPointerEnter={() => hover(i)}
                  onPointerLeave={() => hover(-1)}
                >
                  <rect data-part="hit" x={i * slot} y={0} width={slot} height={HEIGHT} />
                  {bar.current && <rect data-part="band" x={i * slot} y={0} width={slot} height={HEIGHT} />}
                  {helping > 0 && (
                    <rect data-part="helping" x={x} y={HEIGHT - main - helping} width={barWidth} height={helping} />
                  )}
                  {main > 0 && (
                    <rect
                      data-part="main"
                      x={x}
                      y={HEIGHT - main}
                      width={barWidth}
                      height={main}
                      fill={`url(#${gradientId})`}
                    />
                  )}
                </g>
              );
            })}
          <line data-part="baseline" x1={0} x2={width} y1={HEIGHT + 0.5} y2={HEIGHT + 0.5} />
          {average !== undefined && (
            <line data-part="average" x1={0} x2={width} y1={HEIGHT - tall(average)} y2={HEIGHT - tall(average)} />
          )}
        </svg>
      </div>
      {averageText && (
        <span id={averageId} className="sr-only">
          {averageText}
        </span>
      )}
      {looked && width > 0 && (
        <ChartTooltip
          x={(active + 0.5) * slot}
          chartWidth={width}
          title={barName(looked, messages.months)}
          value={formatValue(looked.main)}
          notes={averageText ? [...notes(looked), averageText] : notes(looked)}
        />
      )}
      <ChartTable
        caption={label}
        headers={[messages.period, messages.value, messages.helping, messages.note]}
        rows={rows}
      />
    </SbBox>
  );
}
