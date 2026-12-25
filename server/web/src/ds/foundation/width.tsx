import {
  createContext,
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

// `null` without a provider: the viewport's width then stands in.
const WidthContext = createContext<SbWidth | null>(null);

const widthOf = (px: number): SbWidth => (px < MEDIUM ? 'phone' : px < WIDE ? 'medium' : 'wide');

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

/** Measures its own element and hands its width's name (RESPONSIVE.md) to everything inside. */
export function SbWidthProvider({ children, ...rest }: SbWidthProviderProps) {
  const ref = useRef<HTMLDivElement>(null);
  // The window's for the first render; the element's own replaces it before anything is painted.
  const [width, setWidth] = useState(() => widthOf(window.innerWidth));

  useLayoutEffect(() => {
    const element = ref.current!;
    const measured = element.getBoundingClientRect().width;
    if (measured > 0) setWidth(widthOf(measured));
    // A width of 0 is no layout (the element hidden, or not laid out yet), not a phone: it keeps the last width, so a
    // page does not swap to its phone layout and lose what is under way there.
    const observer = new ResizeObserver(([entry]) => {
      if (entry && entry.contentRect.width > 0) setWidth(widthOf(entry.contentRect.width));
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
