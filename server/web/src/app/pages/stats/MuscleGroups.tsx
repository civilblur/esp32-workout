/** Sets or volume a week of each muscle group and of all of them (`WebStats.dc.html`). */
import { useState } from 'react';

import type { MuscleGroupsReply, StatsRange } from '../../../api/types';
import { SbBars, SbBox, SbCard, SbSegmented, SbText, useSbWidth, type SbBarItem } from '../../../ds';
import { addDays, isoWeek, weekStart } from '../../../model/days';
import { copy } from '../../copy';
import { MuscleIcon } from '../../graphics/MuscleIcon';
import { muscleRows, type MuscleMetric, type MuscleRow } from './statsModel';

const words = copy.stats;
const metrics = [
  { value: 'sets' as const, label: words.setsMetric },
  { value: 'volume' as const, label: words.volumeMetric },
];

// Icon, name, bars, the last week and the average, as the mockup's columns; the numbers widen for kg.
const WIDE_GRID = 'grid-cols-[28px_6rem_minmax(0,1fr)_minmax(3rem,max-content)_minmax(3rem,max-content)] gap-x-sb-sm';
const PHONE_GRID = 'grid-cols-[28px_5.5rem_minmax(0,1fr)_minmax(2rem,max-content)_minmax(2.5rem,max-content)] gap-x-sb-xs';

function Head({ text, end, className }: { text: string; end?: boolean; className?: string }) {
  return (
    <SbText variant="label" tone="description" className={`${end ? 'text-end' : ''} ${className ?? ''}`}>
      {text}
    </SbText>
  );
}

interface RowProps {
  row: MuscleRow;
  metric: MuscleMetric;
  /** The number of the week `last` is of. */
  week: number;
  /** A full bar. */
  max: number;
}

function Row({ row, metric, week, max }: RowProps) {
  const name = row.group === null ? words.allGroups : copy.groups[row.group];
  const summary = metric === 'sets' ? words.muscleChart : words.muscleVolumeChart;
  return (
    <>
      {row.group === null ? (
        <span />
      ) : (
        // The name beside it says which group it is.
        <span aria-hidden="true" className="flex justify-center">
          <MuscleIcon primary={row.group} secondary={[]} label={copy.trains(name)} />
        </span>
      )}
      <SbText variant={row.group === null ? 'label' : 'body'}>{name}</SbText>
      <SbBars
        label={summary(name, row.last, week, row.avg)}
        bars={row.bars}
        max={max}
        colorGroup={row.group ?? undefined}
        className="min-w-0"
      />
      <SbText variant="title" className="text-end tabular-nums">
        {row.last}
      </SbText>
      <SbText variant="title" tone="description" className="text-end tabular-nums">
        {row.avg}
      </SbText>
    </>
  );
}

const fullBar = (rows: MuscleRow[]) =>
  Math.max(0, ...rows.flatMap((row) => row.bars.map((bar: SbBarItem) => bar.main + (bar.helping ?? 0))));

function Legend({ metric }: { metric: MuscleMetric }) {
  const entries = [
    [words.mainSets, 'size-2 bg-sb-on-surface'],
    // Volume is of the main sets alone.
    ...(metric === 'sets' ? [[words.helpingSets, 'size-2 bg-sb-on-surface/50']] : []),
  ] as [string, string][];
  return (
    <SbBox direction="row" gap="md" align="center" wrap>
      {entries.map(([text, mark]) => (
        <SbBox as="span" key={text} direction="row" gap="xs" align="center">
          <span aria-hidden="true" className={mark} />
          <SbText variant="label" tone="description">
            {text}
          </SbText>
        </SbBox>
      ))}
    </SbBox>
  );
}

interface Props {
  reply: MuscleGroupsReply;
  range: StatsRange;
  today: string;
}

export function MuscleGroups({ reply, range, today }: Props) {
  const width = useSbWidth();
  const [metric, setMetric] = useState<MuscleMetric>('sets');
  const { total, rows } = muscleRows(reply, metric, today, range);
  const week = isoWeek(addDays(weekStart(today), -7));
  const phone = width === 'phone';
  const grid = `grid items-center gap-y-sb-xs ${phone ? PHONE_GRID : WIDE_GRID}`;
  const perWeek = metric === 'sets' ? words.setsPerWeek : words.volumePerWeek;
  const max = fullBar(rows);
  // Two lists that stand side by side only where both have room for their bars (the mockup's 26rem).
  const columns = phone ? [rows] : [rows.slice(0, 6), rows.slice(6)];
  const lastHead = <Head text={words.week(week)} end />;

  return (
    <SbCard
      title={words.muscleGroups}
      action={
        <SbBox direction="column" gap="2xs" width={phone ? 'full' : 'auto'}>
          <SbText variant="label" tone="description" aria-hidden="true">
            {words.metric}
          </SbText>
          <SbSegmented
            label={words.metric}
            value={metric}
            onValueChange={setMetric}
            options={metrics}
            width={phone ? 'full' : 'auto'}
          />
        </SbBox>
      }
    >
      <Legend metric={metric} />
      {total.bars.length === 0 ? (
        // ALL with only this week: no complete week to draw.
        <SbText variant="body" tone="description">
          {words.noSessions}
        </SbText>
      ) : (
        <>
      <SbBox className={`${grid} border-b border-sb-outline pb-sb-md`}>
        {phone ? (
          <Head text={perWeek} className="col-span-3" />
        ) : (
          <>
            <span />
            <span />
            <Head text={perWeek} />
          </>
        )}
        {lastHead}
        <Head text={words.avg} end />
        <Row row={total} metric={metric} week={week} max={fullBar([total])} />
      </SbBox>
      <SbBox
        data-testid="muscle-lists"
        className={`grid gap-x-sb-xl gap-y-sb-md ${phone ? 'grid-cols-1' : 'grid-cols-[repeat(auto-fit,minmax(min(26rem,100%),1fr))]'}`}
      >
        {columns.map((column) => (
          <SbBox key={column[0]!.group} className={`${grid} content-start`}>
            {phone ? (
              <Head text={words.group} className="col-span-3" />
            ) : (
              <>
                <span />
                <Head text={words.group} />
                <Head text={perWeek} />
              </>
            )}
            {lastHead}
            <Head text={words.avg} end />
            {column.map((row) => (
              <Row key={row.group} row={row} metric={metric} week={week} max={max} />
            ))}
            <span />
            <span />
            <SbBox direction="row" justify="between" aria-hidden="true">
              <Head text={total.bars[0]!.label!} />
              <Head text={total.bars.at(-1)!.label!} />
            </SbBox>
            <span />
            <span />
          </SbBox>
        ))}
      </SbBox>
        </>
      )}
    </SbCard>
  );
}
