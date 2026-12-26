import { act, renderHook } from '@testing-library/react';

import { resetServerClockForTest, restoreServerOffset, serverNow } from '../model/serverClock';
import { useRedrawAt } from './useRunningSession';

afterEach(() => {
  vi.useRealTimers();
  resetServerClockForTest();
});

test('the timer is set again while the end has not come by the server time (its offset dropped)', () => {
  vi.useFakeTimers({ now: 0 });
  resetServerClockForTest();
  restoreServerOffset(30_000);
  const end = 100_000;
  let running = true;
  renderHook(() => {
    running = serverNow() < end;
    useRedrawAt(running ? end : undefined);
  });
  restoreServerOffset(0);
  // The timer set by the old offset: 30 s early by the new one.
  act(() => vi.advanceTimersByTime(70_000));
  expect(running).toBe(true);
  act(() => vi.advanceTimersByTime(30_000));
  expect(running).toBe(false);
  expect(vi.getTimerCount()).toBe(0);
});

test('an end further off than a timer can wait does not fire at once', () => {
  vi.useFakeTimers({ now: 0 });
  resetServerClockForTest();
  let renders = 0;
  renderHook(() => {
    renders += 1;
    useRedrawAt(2 ** 31 + 1000);
  });
  act(() => vi.advanceTimersByTime(1000));
  expect(renders).toBe(1);
});
