import { useCallback, useState } from 'react';

/** An element's measured width in px, 0 before the first measure. Charts draw in real pixels from it. */
export function useElementWidth() {
  const [width, setWidth] = useState(0);

  // A callback ref: a chart that first shows "no data" gets its plot later.
  const ref = useCallback((element: Element | null) => {
    if (!element) return undefined;
    const observer = new ResizeObserver(([entry]) => {
      if (entry) setWidth(entry.contentRect.width);
    });
    observer.observe(element);
    return () => observer.disconnect();
  }, []);

  return { ref, width };
}
