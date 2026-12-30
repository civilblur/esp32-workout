/**
 * The screen wake lock (GLOSSARY), held while `active` and the page is visible. Where there is none (plain HTTP, the
 * owner's normal case) the screen-on video plays instead while `active` (`screenOnVideo.ts`).
 */
import { useEffect, useState } from 'react';

import { canPlayScreenOnVideo, startScreenOnVideo } from './screenOnVideo';

export type WakeLockStatus = 'held' | 'video' | 'unavailable' | 'refused';

/** `video`: no wake lock here, the screen-on video stands in. `unavailable`: neither. `refused`: not held, though it could be. */
export function useWakeLock(active: boolean): WakeLockStatus {
  const supported = Boolean(window.isSecureContext) && 'wakeLock' in navigator;
  const video = !supported && canPlayScreenOnVideo();
  const [held, setHeld] = useState(false);

  useEffect(() => {
    if (!active || !video) return;
    const playing = startScreenOnVideo();
    return () => playing?.stop();
  }, [active, video]);

  useEffect(() => {
    if (!active || !supported) return;
    let left = false;
    let asking = false;
    let lock: WakeLockSentinel | null = null;
    const release = (sentinel: WakeLockSentinel) => void sentinel.release().catch(() => {});
    const ask = () => {
      if (asking || (lock && !lock.released) || document.visibilityState !== 'visible') return;
      asking = true;
      navigator.wakeLock
        .request('screen')
        .then(
          (granted) => {
            if (left) return release(granted);
            lock = granted;
            setHeld(true);
            // The browser drops it when the page is hidden.
            granted.addEventListener('release', () => setHeld(false));
          },
          () => setHeld(false),
        )
        .finally(() => {
          asking = false;
        });
    };
    ask();
    document.addEventListener('visibilitychange', ask);
    return () => {
      left = true;
      document.removeEventListener('visibilitychange', ask);
      if (lock) release(lock);
      setHeld(false);
    };
  }, [active, supported]);

  if (video) return 'video';
  if (!supported) return 'unavailable';
  return held ? 'held' : 'refused';
}
