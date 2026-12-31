/**
 * The rest block (`WebSession.dc.html`, states `rest`, `over`, `waiting`): the countdown over a progress line with
 * `+1 MIN`; past the end it counts up in the accent, and past 9:59 over it is gone.
 */
import { useEffect, useState, type Ref } from 'react';

import { SbBox, SbButton, SbText } from '../../../ds';
import { serverNow } from '../../../model/serverClock';
import { restView } from '../../../model/session';
import { copy } from '../../copy';

const words = copy.session;

export interface RestBlockProps {
  /** The set the rest follows: which rest this is, also after `+1 MIN` moved its end. */
  restOf: string;
  /** The rest end, in server time. */
  endMs: number;
  totalMs: number;
  /** The set LOG SET logs next. */
  setNumber: number;
  needsTap: boolean;
  onAddMinute: () => void;
  /** The block, while it is shown. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

/** Redraws 15 ms after each turn of the shown second, before and after the end, as the board does (SL5). */
function useSecondTick(endMs: number, running: boolean): void {
  const [tick, setTick] = useState(0);
  useEffect(() => {
    if (!running) return;
    const untilTurn = (((endMs - serverNow()) % 1000) + 1000) % 1000;
    const timer = setTimeout(() => setTick((n) => n + 1), (untilTurn || 1000) + 15);
    return () => clearTimeout(timer);
  }, [endMs, running, tick]);
}

const clock = (seconds: number) => `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, '0')}`;

export function RestBlock({ restOf, endMs, totalMs, setNumber, needsTap, onAddMinute, ref }: RestBlockProps) {
  const view = restView(endMs, totalMs, serverNow());
  useSecondTick(endMs, view.shown);
  // The rest whose tap line was shown. Once a tap turns sound on, the line keeps its room until that rest ends: the
  // controls under the finger must not move between the press and the release, or a phone's tap lands beside the
  // control it was meant for and is lost (F01). Kept by the rest's set, so a `+1 MIN` keeps it too (review M9).
  const [tapLineOf, setTapLineOf] = useState<string | null>(null);
  if (needsTap && tapLineOf !== restOf) setTapLineOf(restOf);
  if (!view.shown) return null;
  const tapLine = needsTap || tapLineOf === restOf;
  const label = view.over
    ? words.restOver(view.seconds, setNumber)
    : words.restLeft(view.seconds, setNumber, Math.round(totalMs / 1000));
  return (
    <SbBox ref={ref} direction="column" gap="xs" role="timer" aria-label={label}>
      <SbBox direction="row" align="center" gap="sm">
        <SbText variant="display" size="2xl" tone={view.over ? 'accent' : 'default'} className="grow tabular-nums">
          {view.over ? `+${clock(view.seconds)}` : clock(view.seconds)}
        </SbText>
        {!view.over && (
          <SbButton
            label={words.addMinute}
            ariaLabel={words.addMinuteLabel(setNumber)}
            size="lg"
            onClick={onAddMinute}
            className="flex-none"
          />
        )}
      </SbBox>
      <div aria-hidden="true" className="h-0.75 bg-sb-disabled">
        <div data-part="progress" className="h-full bg-sb-accent" style={{ width: `${view.permille / 10}%` }} />
      </div>
      {tapLine && !view.over && (
        <SbText
          variant="body"
          tone="description"
          aria-hidden={needsTap ? undefined : true}
          className={needsTap ? undefined : 'invisible'}
        >
          {words.tapForAlarm}
        </SbText>
      )}
    </SbBox>
  );
}
