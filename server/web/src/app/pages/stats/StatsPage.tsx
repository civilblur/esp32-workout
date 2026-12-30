/**
 * The stats (`WebStats.dc.html`): one range for the page, then the exercises, the muscle groups, consistency and the
 * session log. The numbers come from the server's stats; the routines behind them and the log from the replica. When
 * the stats can't be read (offline), the same numbers are worked out from the replica (F04).
 */
import { useEffect, useState } from 'react';

import type {
  ExerciseSeriesReply,
  MuscleGroupsReply,
  StatsQuery,
  StatsRange,
  TrainingDaysReply,
} from '../../../api/types';
import { SbBox, SbCard, SbPage, SbSegmented, SbText, useSbWidth } from '../../../ds';
import { addDays, localDay, weekStart } from '../../../model/days';
import {
  localExerciseList,
  localExerciseSeries,
  localMuscleGroups,
  localTrainingDays,
} from '../../../model/localStats';
import type { Snapshot } from '../../../model/replica';
import { useReplica } from '../../../model/ReplicaProvider';
import { useApi, useNow } from '../../context';
import { copy } from '../../copy';
import { hrefOf, navigate } from '../../router';
import { OfflineNotice, useServerOffline } from '../../ServerBanner';
import { Consistency } from './Consistency';
import { cardId, ExerciseCards } from './ExerciseCards';
import { ExerciseDetail, type ExerciseStats } from './ExerciseDetail';
import { MuscleGroups } from './MuscleGroups';
import { SessionLog } from './SessionLog';
import { exerciseCard, exerciseOrder, rangeLabel, trainingWeeks, weeksRange } from './statsModel';

const words = copy.stats;
const ranges = Object.entries(words.ranges).map(([value, label]) => ({ value: value as StatsRange, label }));

interface Stats {
  range: StatsRange;
  today: string;
  /** The Monday the range begins with. */
  firstWeek: string;
  days: TrainingDaysReply;
  muscles: MuscleGroupsReply;
  exercises: ExerciseStats[];
}

/** The page's stats of the replies (the server's or the replica's), for `query`. */
function assemble(
  snapshot: Snapshot,
  query: StatsQuery,
  days: TrainingDaysReply,
  muscles: MuscleGroupsReply,
  series: ExerciseSeriesReply[],
): Stats {
  const { range, today } = query;
  const exercises = exerciseOrder(snapshot, series).flatMap((one) => {
    const equipment = snapshot.exercises.find((held) => held.id === one.exercise_id)?.equipment ?? null;
    const card = exerciseCard(one, equipment);
    return card ? [{ series: one, card }] : [];
  });
  // The range itself is one week shorter than what is counted, which for ALL is the reply's own.
  const counted = trainingWeeks(days, range, today);
  const firstWeek = counted[range === 'all' ? 0 : 1]?.start ?? weekStart(today);
  return { range, today, firstWeek, days, muscles, exercises };
}

/** The same stats worked out from the replica, its pending writes too (F04). */
function localStats(snapshot: Snapshot, query: StatsQuery): Stats {
  const weeks = { ...query, range: weeksRange[query.range] };
  const series = localExerciseList(snapshot, query)
    .exercises.filter((entry) => entry.sessions > 0)
    .flatMap((entry) => localExerciseSeries(snapshot, entry.exercise_id, query) ?? []);
  return assemble(snapshot, query, localTrainingDays(snapshot, weeks), localMuscleGroups(snapshot, weeks), series);
}

/**
 * Asked again with each new range and each exchange of the replica. Until the new answer is in what was shown stays;
 * after a failed read the replica's own stats are shown.
 */
function useStats(range: StatsRange) {
  const api = useApi();
  const now = useNow();
  const replica = useReplica();
  const [state, setState] = useState<{ stats: Stats | null; failed: boolean }>({ stats: null, failed: false });

  useEffect(() => {
    let asked = 0;
    /** What the last asking was for, and whether it failed. */
    let askedOf = replica.snapshot();
    let askedOn = '';
    let failed = false;
    const read = async (): Promise<Stats> => {
      const query = { range, today: localDay(now()) };
      // The weeks and groups count one week further back than the range's own reply (W44).
      const weeks = { ...query, range: weeksRange[range] };
      const [days, muscles, list] = await Promise.all([
        api.trainingDays(weeks),
        api.muscleGroups(weeks),
        api.exerciseList(query),
      ]);
      const series = await Promise.all(
        list.exercises
          .filter((entry) => entry.sessions > 0)
          .map((entry) => api.exerciseSeries(entry.exercise_id, query)),
      );
      return assemble(replica.snapshot(), query, days, muscles, series);
    };
    /** The replica's own numbers, for the snapshot and the day they are worked out for. */
    const showLocal = () => {
      askedOf = replica.snapshot();
      askedOn = localDay(now());
      // Before the replica holds anything an empty page would read as an empty history.
      const stats = replica.loaded() ? localStats(askedOf, { range, today: askedOn }) : null;
      setState((held) => ({ stats: stats ?? held.stats, failed: true }));
    };
    const ask = () => {
      const turn = ++asked;
      askedOf = replica.snapshot();
      askedOn = localDay(now());
      failed = false;
      void read().then(
        (stats) => {
          if (turn === asked) setState({ stats, failed: false });
        },
        () => {
          if (turn !== asked) return;
          failed = true;
          showLocal();
        },
      );
    };
    ask();
    // An exchange that brought nothing changes no number; after a failure or on a new day it asks all the same. Failed
    // with the replica offline, the server is asked again once it answers the replica, and meanwhile the replica's
    // numbers are worked out again only when it changes (review M7), not on every probe.
    const stop = replica.subscribeExchanges(() => {
      const changed = replica.snapshot() !== askedOf || localDay(now()) !== askedOn;
      if (failed && replica.offline()) {
        if (changed) showLocal();
      } else if (failed || changed) ask();
    });
    return () => {
      // No answer lands after this.
      asked = Infinity;
      stop();
    };
  }, [api, now, replica, range]);

  return state;
}

function Legend() {
  const dot = 'size-2 rounded-full border-[1.5px]';
  const entries = [
    [words.topSet, `${dot} border-sb-on-surface`],
    [words.newBest, `${dot} border-sb-on-surface bg-sb-on-surface`],
    [words.thisWeek, `${dot} border-sb-accent bg-sb-accent`],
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

interface ExercisesProps {
  stats: Stats;
  openId: string | null;
  onOpen: (exerciseId: string | null) => void;
}

function Exercises({ stats, openId, onOpen }: ExercisesProps) {
  const { exercises, firstWeek, today } = stats;
  // The axis ends today, as the range above says: no month or year of the rest of this week (F12, walk 2026-12-30).
  const last = today;
  // A month's point stands on the month's first day, which may be before the range.
  const first = exercises.reduce((day, { series }) => {
    const from = series.points[0]!.day;
    return from < day ? from : day;
  }, firstWeek);
  const open = exercises.find((entry) => entry.series.exercise_id === openId);

  const close = () => {
    onOpen(null);
    document.getElementById(cardId(openId!))?.focus();
  };

  return (
    <SbCard title={words.exercises} action={<Legend />}>
      {open && (
        <ExerciseDetail key={openId} stats={open} first={first} last={last} today={today} onClose={close} />
      )}
      {exercises.length === 0 ? (
        <SbText variant="body" tone="description">
          {words.noSessions}
        </SbText>
      ) : (
        <ExerciseCards
          stats={exercises}
          openId={openId}
          first={first}
          last={last}
          today={today}
          onPress={(id) => onOpen(id === openId ? null : id)}
        />
      )}
    </SbCard>
  );
}

export function StatsPage({ range }: { range: StatsRange }) {
  const width = useSbWidth();
  const offline = useServerOffline();
  const replica = useReplica();
  const { stats, failed } = useStats(range);
  const [openId, setOpenId] = useState<string | null>(null);
  const wide = width === 'wide';
  // One that left the range stays closed: coming back must not reopen it and take the focus.
  if (openId !== null && stats && !stats.exercises.some(({ series }) => series.exercise_id === openId)) {
    setOpenId(null);
  }
  const dates = stats ? rangeLabel(stats.range, stats.today, stats.firstWeek) : undefined;

  const rangeSwitch = (
    <SbSegmented
      label={words.range}
      value={range}
      onValueChange={(next) => navigate(hrefOf({ name: 'stats', range: next }))}
      options={ranges}
      width={wide ? 'auto' : 'full'}
    />
  );

  return (
    <SbPage
      title={words.title}
      description={dates}
      actions={
        wide && (
          <SbBox direction="column" gap="2xs">
            <SbText variant="label" tone="description" aria-hidden="true">
              {words.range}
            </SbText>
            {rangeSwitch}
          </SbBox>
        )
      }
    >
      {!wide && (
        <SbBox direction="column" gap="xs">
          {rangeSwitch}
          {dates && (
            <SbText variant="body" tone="description" className="tabular-nums">
              {dates}
            </SbText>
          )}
        </SbBox>
      )}
      {stats && (
        <>
          <Exercises stats={stats} openId={openId} onOpen={setOpenId} />
          <MuscleGroups reply={stats.muscles} range={stats.range} today={stats.today} />
          <Consistency reply={stats.days} range={stats.range} today={stats.today} />
          {/* A new range starts at its first rows again. It lists the sessions of the weeks counted above. ALL
              reaches back past the first counted day, so that a hidden session older than that can still be shown
              again. */}
          <SessionLog
            key={stats.range}
            first={stats.range === 'all' ? '' : trainingWeeks(stats.days, stats.range, stats.today)[0]!.start}
            last={addDays(weekStart(stats.today), 6)}
          />
        </>
      )}
      {/* A server that is gone has the banner; this is for the stats failing on their own. */}
      {failed && !offline && <OfflineNotice onRetry={() => void replica.refresh().catch(() => {})} />}
    </SbPage>
  );
}
