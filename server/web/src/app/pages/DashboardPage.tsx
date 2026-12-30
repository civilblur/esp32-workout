/**
 * The dashboard (`WebDashboard.dc.html`), composed as the device's HOME: this week as the one big number, the last
 * session beside it, the training days across, the next routine as one split bar at the foot. The routine and the
 * session come from the replica; the counts from the server's stats, or the replica's own while they can't be read
 * (F04).
 */
import { useEffect, useMemo, useState, type ReactNode } from 'react';

import type { TrainingDaysReply } from '../../api/types';
import {
  SbBox,
  SbDivider,
  SbHeading,
  SbHeatMap,
  SbIcon,
  SbPage,
  SbReadout,
  SbText,
  useSbWidth,
  type SbHeatWeek,
  type SbWidth,
} from '../../ds';
import { addDays, localDay, weekday, weekStart } from '../../model/days';
import type { Routine } from '../../model/records';
import { localTrainingDays } from '../../model/localStats';
import { useOutboxState, useReplica, useSnapshot } from '../../model/ReplicaProvider';
import { isStartable, suggestNext, variantName, type SuggestionReason } from '../../model/suggestion';
import { fulfilledThisYear, lastSession, thisWeek, type LastSession } from '../../model/summary';
import { useApi, useNow } from '../context';
import { copy } from '../copy';
import { hrefOf, openInApp } from '../router';
import { OfflineNotice, useServerOffline } from '../ServerBanner';
import { useRunningSession } from '../useRunningSession';
import { OtherRoutineLayer } from './OtherRoutineLayer';

const words = copy.dashboard;

/** The weeks the map is given; it draws as many of the newest as fit. */
const MAP_WEEKS = 52;
const PHONE_MAP_WEEKS = 16;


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
    let failed = false;
    const read = () => {
      const turn = ++asked;
      void api.trainingDays({ range: 'all', today: localDay(now()) }).then(
        (reply) => {
          if (turn !== asked) return;
          failed = false;
          setState({ reply, failed: false });
        },
        () => {
          if (turn !== asked) return;
          failed = true;
          setState((held) => (held.failed ? held : { reply: held.reply, failed: true }));
        },
      );
    };
    read();
    // Failed with the replica offline: asked again once the server answers it, not on every probe (review M7).
    const stop = replica.subscribeExchanges(() => {
      if (!(failed && replica.offline())) read();
    });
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
      size="3xl"
      value={String(count)}
      unit={words.ofTarget(target)}
      tone="accent"
      description={count < target ? words.moreDays(target - count) : words.targetMet}
    />
  );
}

/** What the bar says beside NEXT: nothing for the plain rotation, which NEXT says already (the device's rule). */
function barReason(reason: SuggestionReason): string | null {
  return reason.kind === 'next_in_rotation' ? null : reasonText(reason);
}

/** What the bar shows: the running session (IN PROGRESS, its sets) or the suggestion (NEXT, its reason). */
interface BarContent {
  label: string;
  /** At the label line's end. */
  detail: string | null;
  routine: Routine | null;
  variantIndex: number;
  /** The session page the main part opens; `null` with nothing to show there. */
  href: string | null;
  running: boolean;
}

/** The running session while it runs, else the suggestion. */
function useBarContent(): BarContent | null {
  const snapshot = useSnapshot();
  const now = useNow();
  const running = useRunningSession();
  if (running) {
    return {
      label: words.inProgress,
      detail: words.setsLogged(running.setCount),
      routine: running.routine,
      variantIndex: running.variantIndex,
      href: running.open ? hrefOf({ name: 'session', routineId: null, variant: null }) : null,
      running: true,
    };
  }
  const suggestion = suggestNext(snapshot, now());
  const routine = suggestion && snapshot.routines.find((r) => r.id === suggestion.routineId);
  if (!suggestion || !routine) return null;
  const { variantIndex } = suggestion;
  const variant = variantIndex < 0 ? null : variantIndex + 1;
  return {
    label: words.next,
    detail: barReason(suggestion.reason),
    routine,
    variantIndex,
    href: hrefOf({ name: 'session', routineId: routine.id, variant }),
    running: false,
  };
}

/**
 * The device's split bar (GLOSSARY). Its main part is a link to the session page (START; with a session running, back
 * to it): the label (NEXT, or IN PROGRESS) with the reason or the session's sets at that line's end, over the routine
 * and its variant. A detail too long for the label line goes under the label. After a divider, the chevron part opens
 * OTHER ROUTINE, never while a session runs. Neither part takes a tap before the outbox's first read: a session that
 * waits only there would be started a second time.
 *
 * Its line is as wide as the header's: the screen's below 900 px, where the section runs to the screen's edges (by the
 * page's padding), and the page's when wide, where only the hover runs past.
 */
function NextBar({ width }: { width: SbWidth }) {
  const content = useBarContent();
  const snapshot = useSnapshot();
  const { ready } = useOutboxState();
  const [choosing, setChoosing] = useState(false);
  const others =
    ready && content && !content.running
      ? snapshot.routines.filter((r) => !r.hidden && r.id !== content.routine?.id && isStartable(snapshot, r))
      : [];
  if (choosing && others.length === 0) setChoosing(false);
  const bleed = { phone: '-mx-sb-md', medium: '-mx-sb-lg', wide: '' }[width];
  const wide = width === 'wide';
  const hoverBleed = !wide ? '' : others.length > 0 ? '-ms-sb-md' : '-mx-sb-md';
  // The text's padding is the bleed's, so the text lines up with the page's edge.
  const px = width === 'medium' ? 'px-sb-lg' : 'px-sb-md';
  const box = `flex min-h-[72px] min-w-0 grow items-center ${px} py-sb-sm ${hoverBleed}`;
  const text = (label: string, detail: string | null, below: ReactNode) => (
    <SbBox direction="column" gap="2xs" className="min-w-0 grow">
      <SbBox direction="row" wrap justify="between" className="gap-x-sb-md">
        <Label text={label} />
        {detail && <Label text={detail} />}
      </SbBox>
      {below}
    </SbBox>
  );
  const routine = content?.routine;
  // The space before it is a word's, not the layout's: it is read out too.
  const variant = routine && content.variantIndex >= 0 ? ` ${variantName(routine, content.variantIndex)}` : null;
  const href = ready ? content?.href : null;
  const name = routine ? (
    <SbText variant="title" className="wrap-anywhere">
      {routine.name}
      {variant && (
        <SbText variant="title" tone="accent">
          {variant}
        </SbText>
      )}
    </SbText>
  ) : (
    // A running session whose routine is gone.
    href && <SbText variant="title">{words.backToSession}</SbText>
  );
  const main = content ? (
    text(content.label, content.detail, name)
  ) : (
    text(
      words.next,
      null,
      <SbText variant="body" tone="description">
        {words.noRoutine}
      </SbText>,
    )
  );
  return (
    <SbBox
      as="section"
      direction="row"
      align="stretch"
      aria-label={content?.label ?? words.next}
      className={`border-t border-sb-outline ${bleed}`}
    >
      {href ? (
        <a href={href} onClick={(event) => openInApp(href, event)} className={`sb-state-layer sb-state-line ${box}`}>
          {main}
        </a>
      ) : (
        <div className={box}>{main}</div>
      )}
      {others.length > 0 && (
        <>
          <SbDivider orientation="vertical" className="my-sb-md" />
          <button
            type="button"
            aria-label={words.otherRoutine.label}
            aria-haspopup="dialog"
            aria-expanded={choosing}
            onClick={() => setChoosing(true)}
            className={`sb-state-layer sb-state-line flex w-[56px] flex-none items-center justify-center ${choosing ? 'bg-sb-accent-container' : ''}`}
          >
            <SbIcon name="chevronDown" size="md" />
          </button>
        </>
      )}
      <OtherRoutineLayer routines={others} open={choosing} onClose={() => setChoosing(false)} />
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
  const { reply: served, failed } = useTrainingDays();
  const snapshot = useSnapshot();
  const today = localDay(now());
  // While the stats can't be read: the replica's own, its pending sets too (F04).
  const loaded = replica.loaded();
  const local = useMemo(
    () => (failed && loaded ? localTrainingDays(snapshot, { range: 'all', today }) : null),
    [failed, loaded, snapshot, today],
  );
  const reply = local ?? served;

  // Phone: THIS WEEK's line wraps under the number, so LAST SESSION keeps its room.
  const phone = width === 'phone';
  return (
    <SbPage title={words.title}>
      <SbBox direction="row" align="start" className={phone ? 'gap-sb-lg' : 'gap-sb-xl'}>
        <SbBox as="section" aria-label={words.thisWeek} className={`flex-none ${phone ? 'max-w-[10rem]' : ''}`}>
          <ThisWeek reply={reply} today={today} />
        </SbBox>
        <SbBox as="section" aria-label={words.lastSession} className="min-w-0 flex-1">
          <Last today={today} />
        </SbBox>
      </SbBox>
      <SbBox as="section" aria-label={words.trainingDays} direction="column" gap="md">
        <SbHeading level={2}>{words.trainingDays}</SbHeading>
        {reply && <TrainingMap reply={reply} today={today} />}
        {/* A server that is gone has the banner; this is for the stats failing on their own. */}
        {failed && !offline && <OfflineNotice onRetry={() => void replica.refresh().catch(() => {})} />}
      </SbBox>
      <NextBar width={width} />
    </SbPage>
  );
}
