/**
 * The rest alarm (spec "The rest timer and its alarm"): set on the page's audio clock while the end is ahead, so it
 * sounds on time in a hidden tab too; set anew when the end moves, the context runs again or the page is seen again;
 * stopped with the next set and on leave. Never more than `MAX_LATE_MS` late, and once for each end.
 */
import { useEffect, useRef, useSyncExternalStore } from 'react';

import type { RestAlarm } from '../../../model/records';
import { serverNow } from '../../../model/serverClock';
import { peekAudioContext, scheduleRestAlarm, subscribeAudio } from '../settings/sounds';

export const MAX_LATE_MS = 2000;

const isRunning = () => peekAudioContext()?.state === 'running';

/** `endMs` in server time, `null` with no rest. `needsTap`: an alarm is to come and only a tap can make it heard. */
export function useRestAlarm(endMs: number | null, kind: RestAlarm): { needsTap: boolean } {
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
      stop = scheduleRestAlarm(kind, context, inS);
    };
    schedule();
    // The audio clock can have stood still while the device slept, with the context still `running`.
    const onVisibility = () => {
      if (document.visibilityState === 'visible') schedule();
    };
    document.addEventListener('visibilitychange', onVisibility);
    return () => {
      document.removeEventListener('visibilitychange', onVisibility);
      notePlayed();
      stop?.();
    };
  }, [endMs, kind, running]);

  return { needsTap: !running && kind !== 'off' && endMs !== null && endMs > serverNow() };
}
