/**
 * The dashboard (`WebDashboard.dc.html`): this week, the next routine and the last session, then the training days.
 * The routine and the session come from the replica; the counts from the server's stats.
 */
import { useEffect, useState, type ReactNode } from 'react';

import type { TrainingDaysReply } from '../../api/types';
import { SbBox, SbHeading, SbHeatMap, SbPage, SbReadout, SbText, useSbWidth, type SbHeatWeek } from '../../ds';
import { addDays, localDay, weekday, weekStart } from '../../model/days';
import { useReplica, useSnapshot } from '../../model/ReplicaProvider';
import { sessionMuscles, suggestNext, variantName, type SuggestionReason } from '../../model/suggestion';
import { fulfilledThisYear, lastSession, thisWeek, type LastSession } from '../../model/summary';
import { useApi, useNow } from '../context';
import { copy } from '../copy';
import { MuscleIcon } from '../graphics/MuscleIcon';
import { OfflineNotice, useServerOffline } from '../ServerBanner';

const words = copy.dashboard;

/** The weeks the map is given; it draws as many of the newest as fit. */
const MAP_WEEKS = 52;
const PHONE_MAP_WEEKS = 16;

/** WebDashboard draws size 72, which its component turns into figures of 0.6 of that. */
const NEXT_ICON_SIZE = 43;

const columns = {
  wide: 'grid-cols-[minmax(0,1fr)_minmax(0,1.4fr)_minmax(0,1fr)]',
  medium: 'grid-cols-2',
  phone: 'grid-cols-1',
};

/**
 * All weeks, for the year's count in week 53 (see `fulfilledThisYear`). Asked again with each exchange of the replica;
 * a failed read keeps what was shown.
 */
function useTrainingDays() {
  const api = useApi();
  const now = useNow();
  const replica = useReplica();
  const [state, setState] = useState<{ reply: TrainingDaysReply | null; failed: boolean }>({
    reply: null,
    failed: false,
  });

  useEffect(() => {
    let asked = 0;
    const read = () => {
      const turn = ++asked;
      void api.trainingDays({ range: 'all', today: localDay(now()) }).then(
        (reply) => {
          if (turn === asked) setState({ reply, failed: false });
        },
        () => {
          if (turn === asked) setState((held) => ({ reply: held.reply, failed: true }));
        },
      );
    };
    read();
    const stop = replica.subscribeExchanges(read);
    return () => {
      // No answer lands after this.
      asked = Infinity;
      stop();
    };
  }, [api, now, replica]);

  return state;
}

export function reasonText(reason: SuggestionReason): string | null {
  switch (reason.kind) {
    case 'next_in_rotation':
      return words.reasonRotation;
    case 'next_in_rotation_add_core':
      return words.reasonRotationCore;
    case 'rested': {
      const [first, second] = reason.groups.map((group) => copy.groups[group]);
      return second === undefined
        ? words.reasonRested(first!, reason.days)
        : words.reasonRestedTwo(first!, second, reason.days);
    }
    case 'not_done_yet':
      return words.reasonNew;
    case 'core_due':
      return words.reasonCore;
    case 'none':
      return null;
  }
}

/** One of the three, with the mockup's line at its left. */
function Column({ label, children }: { label: string; children: ReactNode }) {
  return (
    <SbBox as="section" aria-label={label} ps="md" className="min-w-0 border-l border-sb-outline">
      {children}
    </SbBox>
  );
}

function Label({ text }: { text: string }) {
  return (
    <SbText variant="label" tone="description">
      {text}
    </SbText>
  );
}

function ThisWeek({ reply, today }: { reply: TrainingDaysReply | null; today: string }) {
  if (reply === null) {
    return <Label text={words.thisWeek} />;
  }
  const { count, target } = thisWeek(reply, today);
  return (
    <SbReadout
      label={words.thisWeek}
      value={String(count)}
      unit={words.ofTarget(target)}
      tone="accent"
      description={count < target ? words.moreDays(target - count) : words.targetMet}
      descriptionTone="default"
    />
  );
}

function Next() {
  const snapshot = useSnapshot();
  const now = useNow();
  const suggestion = suggestNext(snapshot, now());
  const routine = suggestion && snapshot.routines.find((r) => r.id === suggestion.routineId);
  const reason = suggestion && reasonText(suggestion.reason);
  const muscles = routine ? sessionMuscles(snapshot, routine, suggestion.variantIndex) : null;
  const trained = muscles ? [...muscles.primary, ...muscles.secondary] : [];
  return (
    <SbBox direction="row" gap="md" align="start" justify="between">
      <SbBox direction="column" gap="2xs" className="min-w-0">
        <Label text={words.next} />
        {!suggestion || !routine ? (
          <SbText variant="body" tone="description">
            {words.noRoutine}
          </SbText>
        ) : (
          <>
            <SbBox direction="row" gap="xs" align="center" wrap>
              <SbText variant="headline">{routine.name}</SbText>
              {suggestion.variantIndex >= 0 && (
                <SbText variant="headline" tone="accent">
                  {variantName(routine, suggestion.variantIndex)}
                </SbText>
              )}
            </SbBox>
            {reason && (
              <SbText variant="body" tone="description">
                {reason}
              </SbText>
            )}
          </>
        )}
      </SbBox>
      {muscles && trained.length > 0 && (
        <MuscleIcon
          {...muscles}
          view="both"
          size={NEXT_ICON_SIZE}
          label={copy.trains(trained.map((group) => copy.groups[group]).join(', '))}
        />
      )}
    </SbBox>
  );
}

function sessionLine({ routineName, variantName: variant }: LastSession): string | undefined {
  if (routineName === null) return undefined;
  return variant === null ? routineName : words.sessionLine(routineName, variant);
}

function Last({ today }: { today: string }) {
  const last = lastSession(useSnapshot(), today);
  if (last === null) {
    return (
      <SbBox direction="column" gap="2xs">
        <Label text={words.lastSession} />
        <SbText variant="body" tone="description">
          {words.noSession}
        </SbText>
      </SbBox>
    );
  }
  const { daysAgo } = last;
  return (
    <SbReadout
      label={words.lastSession}
      value={daysAgo === 0 ? words.today : String(daysAgo)}
      unit={daysAgo === 0 ? undefined : daysAgo === 1 ? words.dayAgo : words.daysAgo}
      description={sessionLine(last)}
    />
  );
}

/** The last `count` weeks up to today's; a week the reply does not hold had no training. */
function mapWeeks(reply: TrainingDaysReply, today: string, count: number): SbHeatWeek[] {
  const monday = weekStart(today);
  const held = new Map(reply.weeks.map((week) => [week.start, week]));
  return Array.from({ length: count }, (_, i) => {
    const start = addDays(monday, 7 * (i + 1 - count));
    const week = held.get(start);
    const current = start === monday;
    return {
      start,
      days: Array.from({ length: 7 }, (_, day) => week?.days.includes(addDays(start, day)) ?? false),
      fulfilled: week?.fulfilled ?? false,
      current,
      futureFrom: current ? weekday(today) + 1 : undefined,
    };
  });
}

function TrainingMap({ reply, today }: { reply: TrainingDaysReply; today: string }) {
  const count = useSbWidth() === 'phone' ? PHONE_MAP_WEEKS : MAP_WEEKS;
  const weeks = mapWeeks(reply, today, count);
  const [shown, setShown] = useState(count);
  const year = fulfilledThisYear(reply, today);
  // The space before it is a word's, not the layout's: it is read out too.
  const ofWeeks = ` ${words.ofWeeks(year.weeks)}`;
  return (
    <>
      <SbHeatMap label={words.mapLabel(shown)} weeks={weeks} onShownWeeksChange={setShown} />
      <SbBox direction="column" gap="2xs">
        <Label text={words.fulfilledYear} />
        <SbText variant="title" className="tabular-nums">
          {year.fulfilled}
          <SbText variant="body" tone="description">
            {ofWeeks}
          </SbText>
        </SbText>
      </SbBox>
    </>
  );
}

export function DashboardPage() {
  const now = useNow();
  const width = useSbWidth();
  const offline = useServerOffline();
  const replica = useReplica();
  const { reply, failed } = useTrainingDays();
  const today = localDay(now());

  return (
    <SbPage title={words.title}>
      <SbBox className={`grid gap-x-sb-xl gap-y-sb-lg ${columns[width]}`}>
        <Column label={words.thisWeek}>
          <ThisWeek reply={reply} today={today} />
        </Column>
        <Column label={words.next}>
          <Next />
        </Column>
        <Column label={words.lastSession}>
          <Last today={today} />
        </Column>
      </SbBox>
      <SbBox as="section" aria-label={words.trainingDays} direction="column" gap="md">
        <SbHeading level={2}>{words.trainingDays}</SbHeading>
        {reply && <TrainingMap reply={reply} today={today} />}
        {/* A server that is gone has the banner; this is for the stats failing on their own. */}
        {!reply && failed && !offline && <OfflineNotice onRetry={() => void replica.refresh().catch(() => {})} />}
      </SbBox>
    </SbPage>
  );
}
