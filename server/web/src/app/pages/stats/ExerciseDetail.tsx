/** One exercise's large chart (`WebStats.dc.html`): the latest numbers, top set or volume, a point's facts. */
import { useEffect, useId, useRef, useState } from 'react';

import type { ExerciseSeriesReply } from '../../../api/types';
import { SbBox, SbHeading, SbIconButton, SbPointChart, SbSegmented, SbText, useSbWidth } from '../../../ds';
import { formatDayShort } from '../../../model/days';
import { formatKg } from '../../../model/kg';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { copy } from '../../copy';
import { chartPoints, type ChartMetric } from './chartPoints';
import { pointDetail, spanDays, type CardNumbers } from './statsModel';

const words = copy.stats;

export interface ExerciseStats {
  series: ExerciseSeriesReply;
  card: CardNumbers;
}

type Point = ExerciseSeriesReply['points'][number];

interface DetailProps {
  stats: ExerciseStats;
  /** The axis's days. */
  first: string;
  last: string;
  today: string;
  onClose: () => void;
}

function Readout({ label, value, unit, tail }: { label: string; value: string; unit?: string; tail?: string }) {
  return (
    <SbBox direction="column" gap="2xs">
      <SbText variant="label" tone="description">
        {label}
      </SbText>
      <SbText variant="display" size="2xl" className="whitespace-nowrap">
        {value}
        {unit && (
          <SbText variant="body" tone="description">
            {unit}
          </SbText>
        )}
        {tail}
      </SbText>
    </SbBox>
  );
}

export function ExerciseDetail({ stats: { series, card }, first, last, today, onClose }: DetailProps) {
  const snapshot = useSnapshot();
  const phone = useSbWidth() === 'phone';
  const titleId = useId();
  const title = useRef<HTMLHeadingElement>(null);
  const [chosen, setChosen] = useState<'top' | 'volume'>('top');
  const [selected, setSelected] = useState<string | null>(null);
  const inReps = card.unit === words.reps;
  const metric: ChartMetric = inReps ? 'reps' : chosen;
  const monthly = series.bucket === 'month';
  const unit = metric === 'volume' ? words.kg : card.unit;

  // The chart opens above the cards: its heading takes the focus, which also scrolls to it.
  useEffect(() => title.current?.focus(), []);

  const routineOf = (point: Point) => {
    if (!monthly) return pointDetail(snapshot, point.session_id);
    return metric === 'volume' ? words.monthVolume : words.monthBest;
  };
  const reading = (point: Point) => {
    if (metric === 'reps') return { value: String(point.reps), unit: ` ${words.reps}` };
    if (metric === 'volume') return { value: formatKg(point.volume_g), unit: ` ${words.kg}` };
    return { value: formatKg(point.weight_g), unit: ` ${words.kgTimes} `, tail: String(point.reps) };
  };
  const readingText = (point: Point) => {
    const { value, unit: after, tail = '' } = reading(point);
    return `${value}${after}${tail}`;
  };
  const monthText = (day: string) => `${copy.months[Number(day.slice(5, 7)) - 1]!.toUpperCase()} ${day.slice(0, 4)}`;

  const points = chartPoints(series, metric, today).map((chartPoint, i) => {
    const point = series.points[i]!;
    return {
      ...chartPoint,
      // Reps belong to one session, and the phone has no room for them over the points (as the device and mockup).
      valueLabel: metric === 'top' && !monthly && !phone ? `×${point.reps}` : undefined,
      valueText: readingText(point),
      dayText: monthly ? monthText(point.day) : undefined,
      detail: routineOf(point),
    };
  });
  const chartName = (metric === 'volume' ? words.volumeChart : words.topSetChart)(
    series.name,
    monthly ? words.perMonth : words.perSession,
    ...spanDays(first, today),
    readingText(series.points[0]!),
    readingText(series.points.at(-1)!),
  );

  const picked = series.points[points.findIndex((point) => point.key === selected)];
  const pickedDay = (day: string) => {
    if (monthly) return monthText(day);
    return first.slice(0, 4) === last.slice(0, 4) ? formatDayShort(day) : `${formatDayShort(day)} ${day.slice(0, 4)}`;
  };

  const metricSwitch = !inReps && (
    <SbSegmented
      label={words.metricFor(series.name)}
      value={chosen}
      onValueChange={setChosen}
      width={phone ? 'full' : 'auto'}
      options={[
        { value: 'top', label: words.topSet },
        { value: 'volume', label: words.volume },
      ]}
    />
  );
  const close = <SbIconButton icon="close" label={words.closeChart(series.name)} onClick={onClose} />;
  const mid = inReps ? ` ${words.reps}` : ` ${words.kgTimes} `;

  return (
    <SbBox as="section" aria-labelledby={titleId} direction="column" gap="md" pb="lg" className="border-b border-sb-outline">
      <SbBox direction="row" gap="sm" align="center" justify="between" wrap={!phone}>
        <SbHeading level={3} variant="title" id={titleId} ref={title} tabIndex={-1}>
          {series.name}
        </SbHeading>
        {phone ? (
          close
        ) : (
          <SbBox direction="row" gap="xs" align="center">
            {metricSwitch}
            {close}
          </SbBox>
        )}
      </SbBox>
      {phone && metricSwitch}
      <SbBox className={phone ? 'grid grid-cols-2 gap-sb-md' : 'flex flex-wrap gap-x-sb-xl gap-y-sb-md'}>
        <Readout label={words.latestTopSet} value={card.big} unit={mid} tail={card.reps} />
        <Readout label={words.change} value={card.change} unit={card.changeUnit && ` ${card.changeUnit}`} />
        <Readout label={words.sessions} value={card.count} />
      </SbBox>
      <SbPointChart
        // A new metric is a new chart: no cursor left over from the old one.
        key={metric}
        label={chartName}
        points={points}
        first={first}
        last={last}
        unit={unit}
        size="lg"
        selectedKey={selected}
        onPointSelect={setSelected}
        tooltipHidden={phone}
      />
      {/* Always there, so what is put in it is announced. */}
      {phone && (
        <SbBox
          role="status"
          direction="column"
          gap="2xs"
          className={picked ? 'border border-sb-on-surface px-sb-sm py-sb-xs' : undefined}
        >
          {picked && (
            <>
              <SbText variant="label" tone="description">
                {pickedDay(picked.day)}
              </SbText>
              <SbText variant="title" className="tabular-nums">
                {reading(picked).value}
                <SbText variant="body" tone="description">
                  {reading(picked).unit}
                </SbText>
                {reading(picked).tail}
              </SbText>
              <SbText variant="body" tone="description">
                {routineOf(picked)}
              </SbText>
            </>
          )}
        </SbBox>
      )}
    </SbBox>
  );
}
