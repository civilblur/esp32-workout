import { createContext, useContext, useLayoutEffect, useRef, useState, type HTMLAttributes, type ReactNode } from 'react';
import type { SbWidth } from './types';

// Without a provider: wide, as a page that nothing measures.
const WidthContext = createContext<SbWidth>('wide');

const widthOf = (px: number): SbWidth => (px < 600 ? 'phone' : px < 900 ? 'medium' : 'wide');

export interface SbWidthProviderProps extends HTMLAttributes<HTMLDivElement> {
  /** What gets the width: the app's shell. */
  children: ReactNode;
}

/** Measures its own element and hands its width's name (RESPONSIVE.md) to everything inside. */
export function SbWidthProvider({ children, ...rest }: SbWidthProviderProps) {
  const ref = useRef<HTMLDivElement>(null);
  // The window's until the element is measured, before the first paint.
  const [width, setWidth] = useState(() => widthOf(window.innerWidth));

  useLayoutEffect(() => {
    const observer = new ResizeObserver(([entry]) => {
      if (entry) setWidth(widthOf(entry.contentRect.width));
    });
    observer.observe(ref.current!);
    return () => observer.disconnect();
  }, []);

  return (
    <div {...rest} ref={ref} data-component="SbWidthProvider" data-width={width}>
      <WidthContext value={width}>{children}</WidthContext>
    </div>
  );
}

export function useSbWidth(): SbWidth {
  return useContext(WidthContext);
}
