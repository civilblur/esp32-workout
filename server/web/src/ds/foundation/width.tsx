import {
  createContext,
  useCallback,
  useContext,
  useLayoutEffect,
  useRef,
  useState,
  useSyncExternalStore,
  type HTMLAttributes,
  type ReactNode,
} from 'react';
import type { SbWidth } from './types';

const MEDIUM = 600;
const WIDE = 900;
/**
 * How far past a threshold the element must grow before the layout goes up a size (RESPONSIVE.md). Going down takes
 * the threshold itself. Without it, anything that narrows the element only in the wider layout (a scrollbar that only
 * the wide page needs is 15 px) would switch the size back and forth for good; 16 px is more than such a change.
 */
const UP_MARGIN = 16;

// `null` without a provider: the viewport's width then stands in.
const WidthContext = createContext<SbWidth | null>(null);

const widthOf = (px: number): SbWidth => (px < MEDIUM ? 'phone' : px < WIDE ? 'medium' : 'wide');

const ORDER: SbWidth[] = ['phone', 'medium', 'wide'];

/** The size for `px` coming from `held`: down at once, up only past the threshold and `UP_MARGIN`. */
function nextWidth(held: SbWidth, px: number): SbWidth {
  const plain = widthOf(px);
  if (ORDER.indexOf(plain) <= ORDER.indexOf(held)) return plain;
  const up = widthOf(px - UP_MARGIN);
  return ORDER.indexOf(up) > ORDER.indexOf(held) ? up : held;
}

const viewportQueries = [MEDIUM, WIDE].map((px) => `(min-width: ${px}px)`);

function subscribeViewport(onChange: () => void): () => void {
  const queries = viewportQueries.map((query) => window.matchMedia(query));
  for (const query of queries) query.addEventListener('change', onChange);
  return () => {
    for (const query of queries) query.removeEventListener('change', onChange);
  };
}

function viewportWidth(): SbWidth {
  const [medium, wide] = viewportQueries.map((query) => window.matchMedia(query).matches);
  return wide ? 'wide' : medium ? 'medium' : 'phone';
}

export interface SbWidthProviderProps extends HTMLAttributes<HTMLDivElement> {
  /** What gets the width: the app's shell. */
  children: ReactNode;
}

/**
 * Measures its own element and hands its width's name (RESPONSIVE.md) to everything inside. It measures the element,
 * not the viewport, so a shell set in a narrower frame gets its own size; a size goes up only past the threshold and a
 * margin (`nextWidth`), so a layout that changes the element's width a little can never switch back and forth.
 */
export function SbWidthProvider({ children, ...rest }: SbWidthProviderProps) {
  const ref = useRef<HTMLDivElement>(null);
  // The window's for the first render; the element's own replaces it before anything is painted.
  const [width, setWidth] = useState(() => widthOf(window.innerWidth));

  useLayoutEffect(() => {
    const element = ref.current!;
    const measured = element.getBoundingClientRect().width;
    if (measured > 0) setWidth((held) => nextWidth(held, measured));
    // A width of 0 is no layout (the element hidden, or not laid out yet), not a phone: it keeps the last width, so a
    // page does not swap to its phone layout and lose what is under way there.
    const observer = new ResizeObserver(([entry]) => {
      if (entry && entry.contentRect.width > 0) setWidth((held) => nextWidth(held, entry.contentRect.width));
    });
    observer.observe(element);
    return () => observer.disconnect();
  }, []);

  return (
    <div {...rest} ref={ref} data-component="SbWidthProvider" data-width={width}>
      <WidthContext value={width}>{children}</WidthContext>
    </div>
  );
}

/** The nearest provider's width; outside one, the viewport's. */
export function useSbWidth(): SbWidth {
  const measured = useContext(WidthContext);
  const viewport = useSyncExternalStore(subscribeViewport, viewportWidth);
  return measured ?? viewport;
}

/**
 * Whether `minPx` fits in the element's width: a list and its editor side by side (RESPONSIVE.md "Tablet"), else the
 * editor is a panel. Measured before the first paint and on every resize; as with the width's names, it turns false
 * under `minPx` and true again only from `minPx` + `UP_MARGIN`, so a scrollbar that comes with one layout cannot flip
 * it. Until it is measured it is `null`: decide nothing yet (it is measured before the first paint).
 */
export function useSbFits(minPx: number): {
  ref: (element: HTMLElement | null) => (() => void) | undefined;
  fits: boolean | null;
} {
  const [fits, setFits] = useState<boolean | null>(null);
  const ref = useCallback(
    (element: HTMLElement | null) => {
      if (!element) return undefined;
      const take = (px: number) => {
        if (px > 0) setFits((held) => (held === false ? px >= minPx + UP_MARGIN : px >= minPx));
      };
      take(element.getBoundingClientRect().width);
      const observer = new ResizeObserver(([entry]) => entry && take(entry.contentRect.width));
      observer.observe(element);
      return () => observer.disconnect();
    },
    [minPx],
  );
  return { ref, fits };
}
