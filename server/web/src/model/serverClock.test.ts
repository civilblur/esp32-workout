import { noteServerTime, resetServerClockForTest, restoreServerOffset, serverNow, serverOffset } from './serverClock';

beforeEach(() => {
  vi.useFakeTimers({ now: 1_000_000 });
});

afterEach(() => {
  resetServerClockForTest();
  vi.useRealTimers();
});

/** A reply without delay from a server whose clock is `offset` ms ahead. */
function sample(offset: number): void {
  const now = Date.now();
  noteServerTime(now + offset, now, now);
}

test('no sample: the browser’s clock', () => {
  expect(serverOffset()).toBeNull();
  expect(serverNow()).toBe(Date.now());
});

test('serverNow follows the median offset', () => {
  for (const offset of [100, 120, 5000, 110, 115]) sample(offset);
  expect(serverOffset()).toBe(115);
  expect(serverNow()).toBe(Date.now() + 115);
  vi.advanceTimersByTime(60_000);
  expect(serverNow()).toBe(Date.now() + 115);
});

test('only the last five samples count', () => {
  for (const offset of [9000, 9000, 9000, 1, 2, 3, 4, 5]) sample(offset);
  expect(serverOffset()).toBe(3);
});

test('times stay whole milliseconds', () => {
  noteServerTime(1_000_100, 999_999, 1_000_000);
  expect(serverOffset()).toBe(101);
  sample(102);
  expect(Number.isInteger(serverNow())).toBe(true);
});

test('a restored offset counts until samples come', () => {
  restoreServerOffset(-3000);
  expect(serverOffset()).toBe(-3000);
  expect(serverNow()).toBe(Date.now() - 3000);
  sample(50);
  expect(serverNow()).toBe(Date.now() + 50);
  restoreServerOffset(-3000);
  expect(serverNow()).toBe(Date.now() + 50);
});
