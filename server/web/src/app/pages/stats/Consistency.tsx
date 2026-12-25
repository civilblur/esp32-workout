/** The range's training days as squares, and its numbers (`WebStats.dc.html`). */
import type { TrainingDaysReply } from '../../../api/types';
import { SbBox, SbCard, SbHeatMap, SbReadout, SbText, useSbWidth, type SbHeatWeek } from '../../../ds';
import { addDays, weekday, weekStart } from '../../../model/days';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { copy } from '../../copy';
import { consistency, spanDays } from './statsModel';

const words = copy.stats;

function heatWeeks(reply: TrainingDaysReply, today: string): SbHeatWeek[] {
  const monday = weekStart(today);
  return reply.weeks.map((week) => {
    const current = week.start === monday;
    return {
      start: week.start,
      days: Array.from({ length: 7 }, (_, day) => week.days.includes(addDays(week.start, day))),
      fulfilled: week.fulfilled,
      current,
      futureFrom: current ? weekday(today) + 1 : undefined,
    };
  });
}

function Legend() {
  const entries = [
    // As the map's past days.
    [words.trained, 'size-2 bg-sb-on-surface opacity-(--sb-opacity-heat-day)'],
    [words.thisWeek, 'size-2 bg-sb-accent'],
  ] as const;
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

export function Consistency({ reply, today }: { reply: TrainingDaysReply; today: string }) {
  const width = useSbWidth();
  const snapshot = useSnapshot();
  const numbers = consistency(reply, snapshot, today);
  const [first, last] = spanDays(reply.weeks[0]?.start ?? weekStart(today), today);
  const wide = width === 'wide';

  return (
    <SbCard title={words.consistency} action={<Legend />}>
      <SbBox className={`grid items-start gap-sb-lg ${wide ? 'grid-cols-[minmax(0,1fr)_auto]' : 'grid-cols-1'}`}>
        <SbHeatMap
          label={words.mapLabel(first, last, numbers.fulfilled, numbers.completeWeeks)}
          weeks={heatWeeks(reply, today)}
          className="min-w-0"
        />
        <SbBox className={`grid gap-sb-lg ${width === 'phone' ? 'grid-cols-2' : 'grid-flow-col justify-start'}`}>
          <SbReadout
            label={words.fulfilledWeeks}
            value={String(numbers.fulfilled)}
            unit={words.of(numbers.completeWeeks)}
            description={words.target(numbers.target)}
          />
          <SbReadout label={words.trainingDays} value={String(numbers.trainingDays)} />
          <SbReadout label={words.sessionsLog} value={String(numbers.sessions)} />
        </SbBox>
      </SbBox>
    </SbCard>
  );
}
