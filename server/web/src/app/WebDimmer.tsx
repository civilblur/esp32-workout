/**
 * GLOSSARY "Web relative brightness": the black layer over the whole page while THIS SCREEN's choice is on and the
 * relative brightness light reports a level; taps go through it. Nothing while off, or with no level heard, or while
 * the system asks for more contrast (code review 2026-12-30).
 */
import { useHaLiveLight } from '../model/useHaLive';
import { dimOpacity, screenPct, useWebDimming } from '../model/webDimming';

export function WebDimmer() {
  const [on] = useWebDimming();
  const light = useHaLiveLight();
  if (!on || light.pct === null) return null;
  const opacity = dimOpacity(screenPct(light.pct, light.strongestPct));
  if (opacity <= 0) return null;
  return (
    <div
      aria-hidden="true"
      data-part="web-dimmer"
      // Never under "more contrast" (a layer lowers the page's contrast); its fade only where motion is welcome.
      className="pointer-events-none fixed inset-0 z-[9999] bg-black contrast-more:hidden motion-safe:transition-opacity motion-safe:duration-1000"
      // The level's opacity: a value per light level, which no token has.
      style={{ opacity }}
    />
  );
}
