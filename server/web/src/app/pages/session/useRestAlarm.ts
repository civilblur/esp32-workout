/**
 * The rest alarm (spec "The rest timer and its alarm"): set on the page's audio clock while the end is ahead, so it
 * sounds on time in a hidden tab too; set anew when the end moves, the context runs again or the page is seen again;
 * stopped with the next set and on leave. Never more than `MAX_LATE_MS` late, and once for each end. It rings from the
 * end for the settings' `stopS` seconds (GLOSSARY "Alarm stops after"), or with 0 until a tap; a tap or a key on the
 * page while it rings stops it sooner.
 */
import { useEffect, useRef, useSyncExternalStore } from 'react';

import type { RestAlarm, RestAlarmStop } from '../../../model/records';
import { serverNow } from '../../../model/serverClock';
import { peekAudioContext, ringPeriodS, scheduleRestAlarm, subscribeAudio, type AudioLike } from '../settings/sounds';

export const MAX_LATE_MS = 2000;

/** Until a tap, the alarm is set this far ahead on the audio clock at a time, at least (whole sounds)… */
const AHEAD_S = 120;
/** …and set further once less than this is left; a hidden tab's timer may run only once a minute. */
const LEAD_S = 90;
export const EXTEND_MS = 15_000;

/** The alarm from `inS` on, until a tap: set a stretch at a time, so it rings on in a hidden tab. */
function ringUntilTapped(kind: RestAlarm, context: AudioLike, inS: number): () => void {
  const period = ringPeriodS(kind);
  const stretch = Math.ceil(AHEAD_S / period) * period;
  const start = context.currentTime + inS;
  const stops: (() => void)[] = [];
  let until = 0;
  const extend = (first = false) => {
    // A timer held back past what was set: go on from now, on the beat, never setting sounds in the past.
    const now = context.currentTime;
    if (start + until < now) until = Math.ceil((now - start) / period) * period;
    // The first stretch at once, however far the end is: a hidden tab's timer may come late.
    while (first || start + until < now + LEAD_S) {
      first = false;
      stops.push(scheduleRestAlarm(kind, context, start + until - now, stretch));
      until += stretch;
    }
  };
  extend(true);
  const timer = setInterval(() => extend(), EXTEND_MS);
  return () => {
    clearInterval(timer);
    stops.forEach((stop) => stop());
  };
}

const isRunning = () => peekAudioContext()?.state === 'running';

/** `endMs` in server time, `null` with no rest. `needsTap`: an alarm is to come and only a tap can make it heard. */
export function useRestAlarm(endMs: number | null, kind: RestAlarm, stopS: RestAlarmStop): { needsTap: boolean } {
  const running = useSyncExternalStore(subscribeAudio, isRunning);
  /** The end whose alarm the audio clock has reached. */
  const played = useRef<number | null>(null);

  useEffect(() => {
    const context = peekAudioContext();
    if (!running || !context || endMs === null || kind === 'off') return;
    let stop: (() => void) | undefined;
    let at = Infinity;
    const notePlayed = () => {
      if (context.currentTime >= at) played.current = endMs;
    };
    const schedule = () => {
      notePlayed();
      if (played.current === endMs) return;
      stop?.();
      stop = undefined;
      at = Infinity;
      const inMs = endMs - serverNow();
      if (inMs < -MAX_LATE_MS) return;
      const inS = Math.max(0, inMs) / 1000;
      at = context.currentTime + inS;
      stop =
        stopS === 0
          ? ringUntilTapped(kind, context, inS)
          : scheduleRestAlarm(kind, context, inS, stopS + Math.min(0, inMs) / 1000);
    };
    schedule();
    // While it rings, any tap or key on the page stops it; before its end one does nothing to it.
    const onTap = () => {
      if (stop === undefined || context.currentTime < at) return;
      played.current = endMs;
      stop();
      stop = undefined;
    };
    document.addEventListener('pointerdown', onTap, true);
    document.addEventListener('keydown', onTap, true);
    // The audio clock can have stood still while the device slept, with the context still `running`.
    const onVisibility = () => {
      if (document.visibilityState === 'visible') schedule();
    };
    document.addEventListener('visibilitychange', onVisibility);
    return () => {
      document.removeEventListener('visibilitychange', onVisibility);
      document.removeEventListener('pointerdown', onTap, true);
      document.removeEventListener('keydown', onTap, true);
      notePlayed();
      stop?.();
    };
  }, [endMs, kind, stopS, running]);

  return { needsTap: !running && kind !== 'off' && endMs !== null && endMs > serverNow() };
}
