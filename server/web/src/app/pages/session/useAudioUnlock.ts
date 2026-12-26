/** A browser plays sound only after a tap: any tap or key on the page makes the audio context, or wakes it. */
import { useEffect } from 'react';

import { getAudioContext } from '../settings/sounds';

// `pointerup` too: a touch counts as the user's own act only when the finger lifts.
const EVENTS = ['pointerdown', 'pointerup', 'keydown'] as const;

export function useAudioUnlock(): void {
  useEffect(() => {
    const unlock = () => void getAudioContext();
    // In the capture phase: a control that stops the event still counts.
    for (const event of EVENTS) document.addEventListener(event, unlock, true);
    return () => {
      for (const event of EVENTS) document.removeEventListener(event, unlock, true);
    };
  }, []);
}
