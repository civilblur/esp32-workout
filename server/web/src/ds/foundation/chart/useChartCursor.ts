import { useRef, useState, type KeyboardEvent } from 'react';

/**
 * Which of a chart's marks is looked at: the hovered one, else the focused one, else `restIndex`. The marks are one tab
 * stop (the last focused, else the newest); arrows, Home and End move between them, Escape puts the tooltip away.
 */
export function useChartCursor(count: number, restIndex = -1) {
  const [hovered, setHovered] = useState(-1);
  const [focused, setFocused] = useState(-1);
  const [lastFocused, setLastFocused] = useState(-1);
  const [dismissed, setDismissed] = useState(false);
  const marks = useRef(new Map<number, SVGElement>());

  const within = (index: number) => (index >= 0 && index < count ? index : -1);
  const looked = within(hovered) >= 0 ? hovered : within(focused) >= 0 ? focused : within(restIndex);
  const tabStop = within(lastFocused) >= 0 ? lastFocused : within(restIndex) >= 0 ? restIndex : count - 1;

  function hover(index: number) {
    setHovered(index);
    setDismissed(false);
  }

  function onKeyDown(event: KeyboardEvent, index: number) {
    if (event.key === 'Escape') {
      setDismissed(true);
      return;
    }
    const next = { ArrowLeft: index - 1, ArrowRight: index + 1, Home: 0, End: count - 1 }[event.key];
    if (next === undefined) return;
    event.preventDefault();
    marks.current.get(Math.min(count - 1, Math.max(0, next)))?.focus();
  }

  /** Brings back a tooltip Escape put away, when the mark is picked again. */
  const restore = () => setDismissed(false);

  /** What a mark's element takes. */
  const markProps = (index: number) => ({
    ref: (element: SVGElement | null) => {
      if (element) marks.current.set(index, element);
      else marks.current.delete(index);
    },
    tabIndex: index === tabStop ? 0 : -1,
    onFocus: () => {
      setFocused(index);
      setLastFocused(index);
      setDismissed(false);
    },
    onBlur: () => setFocused(-1),
    onKeyDown: (event: KeyboardEvent) => onKeyDown(event, index),
  });

  return { active: dismissed ? -1 : looked, hover, restore, markProps };
}
