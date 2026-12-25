/**
 * The dashboard (`WebDashboard.dc.html`), composed as the device's HOME: this week as the one big number, the last
 * session beside it, the training days across, the next routine as one slim bar at the foot. The routine and the
 * session come from the replica; the counts from the server's stats.
 */
import { useEffect, useState, type ReactNode } from 'react';

import type { TrainingDaysReply } from '../../api/types';
import {
  SbBox,
  SbHeading,
  SbHeatMap,
  SbIcon,
  SbPage,
  SbReadout,
  SbText,
  useSbWidth,
  type SbHeatWeek,
} from '../../ds';
import { addDays, localDay, weekday, weekStart } from '../../model/days';
import { useReplica, useSnapshot } from '../../model/ReplicaProvider';
import { suggestNext, variantName, type SuggestionReason } from '../../model/suggestion';
import { fulfilledThisYear, lastSession, thisWeek, type LastSession } from '../../model/summary';
import { useApi, useNow } from '../context';
import { copy } from '../copy';
import { hrefOf, openInApp } from '../router';
import { OfflineNotice, useServerOffline } from '../ServerBanner';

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

/**
 * The device's split bar (GLOSSARY), as one link to the routine's editor: the label with the reason at that line's
 * end, over the routine and its variant, then the web's forward chevron (a page opens, no session starts). Its OTHER
 * ROUTINE part comes with the web session; a reason too long for the label line goes under NEXT. `bleed`: its hover
 * runs past the page's edges, which its line keeps to.
 */
function NextBar({ bleed }: { bleed: boolean }) {
  const snapshot = useSnapshot();
  const now = useNow();
  const suggestion = suggestNext(snapshot, now());
  const routine = suggestion && snapshot.routines.find((r) => r.id === suggestion.routineId);
  const box = `flex min-h-[72px] items-center gap-sb-md px-sb-md py-sb-sm ${bleed ? '-mx-sb-md' : ''}`;
  const text = (reason: string | null, below: ReactNode) => (
    <SbBox direction="column" gap="2xs" className="min-w-0 grow">
      <SbBox direction="row" wrap justify="between" className="gap-x-sb-md">
        <Label text={words.next} />
        {reason && <Label text={reason} />}
      </SbBox>
      {below}
    </SbBox>
  );
  if (!suggestion || !routine) {
    return (
      <div className={box}>
        {text(
          null,
          <SbText variant="body" tone="description">
            {words.noRoutine}
          </SbText>,
        )}
      </div>
    );
  }
  const href = hrefOf({ name: 'routine', id: routine.id });
  // The space before it is a word's, not the layout's: it is read out too.
  const variant = suggestion.variantIndex >= 0 ? ` ${variantName(routine, suggestion.variantIndex)}` : null;
  return (
    <a href={href} onClick={(event) => openInApp(href, event)} className={`sb-state-layer ${box}`}>
      {text(
        barReason(suggestion.reason),
        <SbText variant="title" className="wrap-anywhere">
          {routine.name}
          {variant && (
            <SbText variant="title" tone="accent">
              {variant}
            </SbText>
          )}
        </SbText>,
      )}
      <SbIcon name="forward" size="sm" className="flex-none text-sb-description" />
    </a>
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
        {!reply && failed && !offline && <OfflineNotice onRetry={() => void replica.refresh().catch(() => {})} />}
      </SbBox>
      {/* The bar's text lines up with the page's edge. Its line is as wide as the header's: on a phone the screen's
          width, wide the page's, where only its hover runs past. */}
      <SbBox as="section" aria-label={words.next} className={`border-t border-sb-outline ${phone ? '-mx-sb-md' : ''}`}>
        <NextBar bleed={!phone} />
      </SbBox>
    </SbPage>
  );
}
