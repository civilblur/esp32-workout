/**
 * Motion's switches (DESIGN-LANGUAGE "Motion"). The motion itself is CSS: `motion.css` and each component's own,
 * every rule inside `prefers-reduced-motion: no-preference`. These hooks only say when a part may move, so a part
 * moves once, when it appears, and never on a later render.
 */
import { useEffect, useState, type RefObject } from 'react';
import { delayValues, durationValues } from '../tokens/values';
import './motion.css';

const MOTION_QUERY = '(prefers-reduced-motion: no-preference)';

/** The most columns a chart's wave counts; later ones start with the last. */
export const WAVE_COLUMNS = 60;

/**
 * How long a chart's entrance may take: the page's last stagger, the short step into its section's fade, the wave
 * across its columns, then one draw. A chart that enters keeps `data-entering` for this long.
 */
export const CHART_ENTER_MS =
  7 * delayValues.stagger + durationValues.short + WAVE_COLUMNS * delayValues.wave + durationValues.medium;

/** Motion is on only when the system asks for no reduction; without an answer (jsdom) it is off. */
export function prefersMotion(): boolean {
  return typeof window.matchMedia === 'function' && window.matchMedia(MOTION_QUERY).matches;
}

/**
 * True from the first render for `windowMs`, with motion on: the time a component's entrance runs. A part that
 * appears after it comes at once, and a resize or a new value moves nothing. With `root`, the window also lasts until
 * no entrance inside `root` is still to play or playing, so a part that appeared near the window's end plays its whole
 * entrance and is never cut off halfway.
 */
export function useSbEntering(windowMs: number, root?: RefObject<Element | null>): boolean {
  const [entering, setEntering] = useState(prefersMotion);
  useEffect(() => {
    if (!entering) return;
    let live = true;
    const end = () => {
      const playing = playingEntrances(root?.current ?? null);
      if (playing.length === 0) setEntering(false);
      // A part that appears meanwhile is waited for too.
      else void Promise.allSettled(playing.map((animation) => animation.finished)).then(() => live && end());
    };
    const timer = setTimeout(end, windowMs);
    return () => {
      live = false;
      clearTimeout(timer);
    };
  }, [entering, windowMs, root]);
  return entering;
}

/** The CSS animations inside `element` still to play or playing: entrances (a transition is a hover's or a focus's). */
function playingEntrances(element: Element | null): Animation[] {
  if (element === null || typeof element.getAnimations !== 'function') return [];
  return element
    .getAnimations({ subtree: true })
    .filter((animation) => 'animationName' in animation && animation.playState !== 'finished');
}

/**
 * A closed layer's exit, with motion on: a closed copy of its dialog alone (its scrim is the dialog's own background;
 * the box is gone at once) fades out over the page for the short duration and is then removed. The copy takes no
 * pointer, no focus and is not read out, so the page takes input at once, however the layer was closed or unmounted.
 * It goes in `body`, not where the layer was (a cut card the layer was opened from would clip it), or in the open
 * dialog the layer was opened from, so it shows over that one. A layer that fills the screen (`data-phone`) came in at
 * once and goes at once: no copy.
 */
export function leaveGhost(element: HTMLElement): void {
  if (!prefersMotion() || element.hasAttribute('data-phone')) return;
  const ghost = element.cloneNode(false) as HTMLElement;
  for (const name of ['open', 'id', 'aria-labelledby', 'aria-describedby']) ghost.removeAttribute(name);
  ghost.setAttribute('data-leaving', '');
  ghost.setAttribute('aria-hidden', 'true');
  ghost.inert = true;
  const host = element.parentElement?.closest('dialog[open]') ?? element.ownerDocument.body;
  host.appendChild(ghost);
  setTimeout(() => ghost.remove(), durationValues.short);
}
