import { act, renderHook } from '@testing-library/react';
import { afterEach, beforeEach, expect, test, vi } from 'vitest';
import { setPrefersMotion } from '../../../test/setup';
import { durationValues } from '../tokens/values';
import { leaveGhost, prefersMotion, useSbEntering } from './motion';

beforeEach(() => {
  vi.useFakeTimers();
});

afterEach(() => {
  vi.useRealTimers();
});

test('motion is off unless the system has no preference', () => {
  expect(prefersMotion()).toBe(false);
  setPrefersMotion(true);
  expect(prefersMotion()).toBe(true);
});

test('entering lasts its window once, and only with motion', () => {
  expect(renderHook(() => useSbEntering(500)).result.current).toBe(false);

  setPrefersMotion(true);
  const { result, rerender } = renderHook(() => useSbEntering(500));
  expect(result.current).toBe(true);
  act(() => vi.advanceTimersByTime(499));
  rerender();
  expect(result.current).toBe(true);
  act(() => vi.advanceTimersByTime(1));
  expect(result.current).toBe(false);
  // A render later starts nothing again.
  rerender();
  act(() => vi.advanceTimersByTime(1000));
  expect(result.current).toBe(false);
});

test('with a root, entering lasts until the entrances inside have played: a late part is not cut off', async () => {
  setPrefersMotion(true);
  let finish = () => {};
  const late = {
    animationName: 'sb-enter',
    playState: 'running',
    finished: new Promise<void>((resolve) => (finish = resolve)),
  };
  const root = document.createElement('div');
  let animations: object[] = [late];
  root.getAnimations = () => animations as Animation[];
  const ref = { current: root };
  const { result, rerender } = renderHook(() => useSbEntering(500, ref));
  // The window is over, but a part that appeared near its end still plays its entrance.
  await act(async () => vi.advanceTimersByTime(500));
  rerender();
  expect(result.current).toBe(true);
  // A hover's transition does not hold it.
  animations = [{ transitionProperty: 'color', playState: 'running', finished: new Promise(() => {}) }];
  late.playState = 'finished';
  await act(async () => finish());
  rerender();
  expect(result.current).toBe(false);
});

test('a closed layer leaves a copy of its dialog alone in body with motion on, and none without', () => {
  const parent = document.createElement('div');
  document.body.append(parent);
  const layer = document.createElement('dialog');
  layer.setAttribute('open', '');
  layer.id = 'layer';
  layer.setAttribute('aria-labelledby', 'title');
  layer.innerHTML = '<h2 id="title">Pair a device</h2><button>×</button>';
  parent.append(layer);

  leaveGhost(layer);
  expect(document.querySelector('[data-leaving]')).toBeNull();

  setPrefersMotion(true);
  leaveGhost(layer);
  const ghost = document.querySelector<HTMLElement>('[data-leaving]')!;
  // Over the page, not inside what held the layer (a cut card would clip it).
  expect(ghost.parentElement).toBe(document.body);
  // Its scrim only: no box, closed, out of reach and of the reading order, without an id that would clash.
  expect(ghost.childNodes).toHaveLength(0);
  expect(ghost).not.toHaveAttribute('open');
  expect(ghost.inert).toBe(true);
  expect(ghost).toHaveAttribute('aria-hidden', 'true');
  expect(ghost.id).toBe('');
  expect(ghost).not.toHaveAttribute('aria-labelledby');
  act(() => vi.advanceTimersByTime(durationValues.short - 1));
  expect(ghost.isConnected).toBe(true);
  act(() => vi.advanceTimersByTime(1));
  expect(ghost.isConnected).toBe(false);
  parent.remove();
});

test('a closed copy goes in the open dialog the layer was opened from; a full-screen layer leaves none', () => {
  setPrefersMotion(true);
  const outer = document.createElement('dialog');
  outer.setAttribute('open', '');
  const inner = document.createElement('dialog');
  inner.setAttribute('open', '');
  outer.append(inner);
  document.body.append(outer);
  leaveGhost(inner);
  expect(outer.querySelector('[data-leaving]')?.parentElement).toBe(outer);

  const full = document.createElement('dialog');
  full.setAttribute('data-phone', '');
  document.body.append(full);
  leaveGhost(full);
  expect(document.body.querySelectorAll(':scope > [data-leaving]')).toHaveLength(0);
  act(() => vi.advanceTimersByTime(durationValues.short));
  outer.remove();
  full.remove();
});
