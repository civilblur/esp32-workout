/**
 * Motion's switches (DESIGN-LANGUAGE "Motion"). The motion itself is CSS: `motion.css` and each component's own,
 * every rule inside `prefers-reduced-motion: no-preference`. These hooks only say when a part may move, so a part
 * moves once, when it appears, and never on a later render.
 */
import { useEffect, useState } from 'react';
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
 * appears after it comes at once, and a resize or a new value moves nothing.
 */
export function useSbEntering(windowMs: number): boolean {
  const [entering, setEntering] = useState(prefersMotion);
  useEffect(() => {
    if (!entering) return;
    const timer = setTimeout(() => setEntering(false), windowMs);
    return () => clearTimeout(timer);
  }, [entering, windowMs]);
  return entering;
}

/**
 * A closed layer's exit, with motion on: a copy of it, already closed, fades out over the page for the short duration
 * and is then removed. The copy is only a picture: it takes no pointer, no focus and is not read out, so the page
 * takes input at once, however the layer was closed or unmounted. It goes in `body`, not where the layer was: a cut
 * card the layer was opened from would clip it to its own shape.
 */
export function leaveGhost(element: HTMLElement): void {
  if (!prefersMotion()) return;
  const ghost = element.cloneNode(true) as HTMLElement;
  ghost.removeAttribute('open');
  for (const named of [ghost, ...ghost.querySelectorAll('[id]')]) named.removeAttribute('id');
  ghost.setAttribute('data-leaving', '');
  ghost.setAttribute('aria-hidden', 'true');
  ghost.inert = true;
  element.ownerDocument.body.appendChild(ghost);
  setTimeout(() => ghost.remove(), durationValues.short);
}
