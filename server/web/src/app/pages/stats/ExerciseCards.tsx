/** A card per exercise (`WebStats.dc.html`): its numbers over a small line; a press opens the large chart. */
import { SbBox, SbPointChart, SbText, useSbWidth } from '../../../ds';
import { copy } from '../../copy';
import type { ExerciseStats } from './ExerciseDetail';
import { chartPoints } from './chartPoints';

const words = copy.stats;

export const cardId = (exerciseId: string) => `stats-card-${exerciseId}`;

// DESIGN-LANGUAGE's cut corner, as two layers: the line, and 1 px inside it the face.
const FRAME = '[clip-path:polygon(0_0,calc(100%-16px)_0,100%_16px,100%_100%,0_100%)]';
const FACE = '[clip-path:polygon(0_0,calc(100%-15px)_0,100%_15px,100%_100%,0_100%)]';

function Figure({ label, value, unit, tail, className }: FigureProps) {
  return (
    <SbBox as="span" direction="column" gap="2xs" className={className}>
      <SbText variant="label" tone="description">
        {label}
      </SbText>
      <SbText variant="title" className="whitespace-nowrap tabular-nums">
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

interface FigureProps {
  label: string;
  value: string;
  unit?: string;
  tail?: string;
  className: string;
}

interface CardProps {
  stats: ExerciseStats;
  open: boolean;
  first: string;
  last: string;
  today: string;
  onPress: () => void;
}

function Card({ stats, open, first, last, today, onPress }: CardProps) {
  const { series, card } = stats;
  const inReps = card.unit === words.reps;
  // The spaces are words', not the layout's: they are read out too.
  const mid = inReps ? ` ${words.reps}` : ` ${words.kgTimes} `;
  return (
    <button
      type="button"
      id={cardId(series.exercise_id)}
      aria-pressed={open}
      onClick={onPress}
      className={`group flex w-full cursor-pointer p-px text-start focus-visible:outline-none ${FRAME} ${open ? 'bg-sb-on-surface' : 'bg-sb-outline focus-visible:bg-sb-accent'}`}
    >
      <SbBox
        as="span"
        direction="column"
        gap="xs"
        px="md"
        py="sm"
        className={`min-w-0 grow bg-sb-surface group-hover:bg-sb-accent-container group-focus-visible:bg-sb-accent-container ${FACE}`}
      >
        <SbBox as="span" direction="row" gap="xs" align="baseline" justify="between" pe="xs">
          <SbText variant="title">{series.name}</SbText>
          <SbText variant="label" tone="description" className="shrink-0">
            {card.unit}
          </SbText>
        </SbBox>
        <SbBox as="span" direction="row" gap="md">
          <Figure label={words.topSet} value={card.big} unit={mid} tail={card.reps} className="flex-[1.3_1_0]" />
          <Figure label={words.change} value={card.change} unit={card.changeUnit && ` ${card.changeUnit}`} className="flex-1" />
          <Figure label={words.sessions} value={card.count} className="flex-1 items-end" />
        </SbBox>
        <span aria-hidden="true" className="block">
          <SbPointChart
            label={words.cardChart(series.name)}
            points={chartPoints(series, inReps ? 'reps' : 'top', today)}
            first={first}
            last={last}
            unit={card.unit}
            size="sm"
            interactive={false}
          />
        </span>
      </SbBox>
    </button>
  );
}

interface CardsProps {
  stats: ExerciseStats[];
  openId: string | null;
  first: string;
  last: string;
  today: string;
  onPress: (exerciseId: string) => void;
}

export function ExerciseCards({ stats, openId, first, last, today, onPress }: CardsProps) {
  const columns = useSbWidth() === 'phone' ? 'grid-cols-1' : 'grid-cols-[repeat(auto-fill,minmax(17rem,1fr))]';
  return (
    <SbBox className={`grid gap-sb-md ${columns}`}>
      {stats.map((entry) => (
        <Card
          key={entry.series.exercise_id}
          stats={entry}
          open={entry.series.exercise_id === openId}
          first={first}
          last={last}
          today={today}
          onPress={() => onPress(entry.series.exercise_id)}
        />
      ))}
    </SbBox>
  );
}
