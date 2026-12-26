/** The range's training days as squares, and its numbers (`WebStats.dc.html`). */
import type { StatsRange, TrainingDaysReply } from '../../../api/types';
import { heatMapWidth, SbBox, SbCard, SbHeatMap, SbReadout, SbText, useSbWidth, type SbHeatWeek } from '../../../ds';
import { addDays, weekday, weekStart } from '../../../model/days';
import { useSnapshot } from '../../../model/ReplicaProvider';
import { copy } from '../../copy';
import { consistency, spanDays, trainingWeeks } from './statsModel';

const words = copy.stats;

function heatWeeks(reply: TrainingDaysReply, range: StatsRange, today: string): SbHeatWeek[] {
  const monday = weekStart(today);
  return trainingWeeks(reply, range, today).map((week) => {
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

interface Props {
  reply: TrainingDaysReply;
  range: StatsRange;
  today: string;
}

export function Consistency({ reply, range, today }: Props) {
  const width = useSbWidth();
  const snapshot = useSnapshot();
  const numbers = consistency(reply, snapshot, today, range);
  const weeks = heatWeeks(reply, range, today);
  const [first, last] = spanDays(weeks[0]?.start ?? weekStart(today), today);
  const phone = width === 'phone';

  return (
    <SbCard title={words.consistency} action={<Legend />}>
      {/* As the mockup: the numbers stand beside the map where it has room for every week, else under it. */}
      <SbBox className={`flex items-start gap-sb-lg ${phone ? 'flex-col' : 'flex-wrap'}`}>
        <SbBox data-testid="consistency-map" className="max-w-full min-w-0" style={{ width: heatMapWidth(weeks) }}>
          <SbHeatMap
            label={words.mapLabel(first, last, numbers.fulfilled, numbers.completeWeeks)}
            weeks={weeks}
          />
        </SbBox>
        <SbBox className={phone ? 'grid w-full grid-cols-2 gap-sb-lg' : 'flex flex-wrap gap-sb-lg'}>
          <SbReadout
            label={words.fulfilledWeeks}
            value={String(numbers.fulfilled)}
            countUp
            unit={words.of(numbers.completeWeeks)}
            description={words.target(numbers.target)}
          />
          <SbReadout label={words.trainingDays} value={String(numbers.trainingDays)} countUp />
          <SbReadout label={words.sessionsLog} value={String(numbers.sessions)} countUp />
        </SbBox>
      </SbBox>
    </SbCard>
  );
}
