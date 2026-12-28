import { act, fireEvent, renderHook } from '@testing-library/react';

import type { RestAlarm, RestAlarmStop } from '../../../model/records';
import { resetServerClockForTest } from '../../../model/serverClock';
import { fakeAudio } from '../settings/fakeAudio.test-helper';
import { getAudioContext, resetAudioContextForTest } from '../settings/sounds';
import { useAudioUnlock } from './useAudioUnlock';
import { EXTEND_MS, useRestAlarm } from './useRestAlarm';

const NOW = 1_000_000;

/** The shared context as a fake whose state and clock the test moves. */
function stubAudio(state = 'running') {
  const audio = fakeAudio(10);
  let tell = () => {};
  const context = Object.assign(audio.context, {
    state,
    resume: () => Promise.resolve(),
    addEventListener: (_type: string, listener: () => void) => {
      tell = listener;
    },
  });
  vi.stubGlobal(
    'AudioContext',
    class {
      constructor() {
        return context;
      }
    },
  );
  const become = (next: string) =>
    act(() => {
      context.state = next;
      tell();
    });
  return { ...audio, context, become };
}

/** Pulse rings 1.25 s apart; with 5 s it sounds 4 times. */
function alarm(endMs: number | null, kind: RestAlarm = 'chime', stopS: RestAlarmStop = 5) {
  return renderHook((props: { endMs: number | null }) => useRestAlarm(props.endMs, kind, stopS), {
    initialProps: { endMs },
  });
}

/** When each sound of the ring starts (chime: one tone a sound). */
const starts = (voices: { from: number }[]) => voices.map((v) => v.from);

const comeBack = () => act(() => void document.dispatchEvent(new Event('visibilitychange')));

beforeEach(() => {
  vi.useFakeTimers({ now: NOW });
  resetServerClockForTest();
  resetAudioContextForTest();
});

afterEach(() => {
  vi.useRealTimers();
  vi.unstubAllGlobals();
});

test("scheduled at the rest's end", () => {
  const audio = stubAudio();
  getAudioContext();
  const { result } = alarm(NOW + 52_000);
  expect(starts(audio.voices())).toEqual([52, 54, 56]);
  expect(result.current.needsTap).toBe(false);
});

test('moved by +1 MIN', () => {
  const audio = stubAudio();
  getAudioContext();
  const { rerender } = alarm(NOW + 52_000);
  rerender({ endMs: NOW + 112_000 });
  expect(audio.voices().map((v) => [v.from, v.cancelled])).toEqual([
    [52, true],
    [54, true],
    [56, true],
    [112, undefined],
    [114, undefined],
    [116, undefined],
  ]);
});

test('cancelled on leave and when the next set ends the rest', () => {
  const audio = stubAudio();
  getAudioContext();
  const { rerender, unmount } = alarm(NOW + 52_000);
  rerender({ endMs: null });
  expect(audio.voices()[0]!.cancelled).toBe(true);
  rerender({ endMs: NOW + 90_000 });
  unmount();
  expect(audio.voices().slice(3).every((v) => v.cancelled)).toBe(true);
});

test('Off schedules nothing', () => {
  const audio = stubAudio();
  getAudioContext();
  const { result } = alarm(NOW + 52_000, 'off');
  expect(audio.voices()).toEqual([]);
  expect(result.current.needsTap).toBe(false);
});

test('not played late', () => {
  const audio = stubAudio();
  getAudioContext();
  alarm(NOW - 3000);
  expect(audio.voices()).toEqual([]);
  alarm(NOW - 2000);
  // What is left of its 5 s.
  expect(starts(audio.voices())).toEqual([0, 2]);
});

test('needsTap until a tap', () => {
  const audio = stubAudio();
  const { result } = renderHook(() => {
    useAudioUnlock();
    return useRestAlarm(NOW + 52_000, 'chime', 5);
  });
  expect(result.current.needsTap).toBe(true);
  expect(audio.voices()).toEqual([]);
  act(() => void fireEvent.pointerDown(document.body));
  expect(result.current.needsTap).toBe(false);
  expect(starts(audio.voices())).toEqual([52, 54, 56]);
});

test.each(['pointerUp', 'keyDown'] as const)('%s turns sound on too', (event) => {
  stubAudio();
  const { result } = renderHook(() => {
    useAudioUnlock();
    return useRestAlarm(NOW + 52_000, 'chime', 5);
  });
  act(() => void fireEvent[event](document.body));
  expect(result.current.needsTap).toBe(false);
});

test('a context suspended at the end is not played late', () => {
  const audio = stubAudio();
  getAudioContext();
  const { result } = alarm(NOW + 52_000);
  audio.become('suspended');
  expect(audio.voices()[0]!.cancelled).toBe(true);
  expect(result.current.needsTap).toBe(true);
  vi.setSystemTime(NOW + 60_000);
  audio.become('running');
  expect(audio.voices()).toHaveLength(3);
});

test('a suspension before the end schedules again for what is left', () => {
  const audio = stubAudio();
  getAudioContext();
  alarm(NOW + 52_000);
  audio.become('suspended');
  vi.setSystemTime(NOW + 20_000);
  audio.become('running');
  expect(starts(audio.voices())).toEqual([52, 54, 56, 32, 34, 36]);
});

test('visible again, the alarm is set by the time that is left: the audio clock may have stood still', () => {
  const audio = stubAudio();
  getAudioContext();
  alarm(NOW + 52_000);
  vi.setSystemTime(NOW + 30_000);
  comeBack();
  expect(audio.voices().map((v) => [v.from, v.cancelled])).toEqual([
    [52, true],
    [54, true],
    [56, true],
    [22, undefined],
    [24, undefined],
    [26, undefined],
  ]);
});

test('a sound that has played is neither cut nor played again', () => {
  const audio = stubAudio();
  getAudioContext();
  alarm(NOW + 1000);
  vi.setSystemTime(NOW + 1500);
  audio.context.currentTime = 11.5;
  comeBack();
  audio.become('suspended');
  audio.become('running');
  expect(audio.voices()).toHaveLength(3);
});

test('it rings for the time set in Settings', () => {
  const audio = stubAudio();
  getAudioContext();
  alarm(NOW + 52_000, 'chime', 10);
  expect(starts(audio.voices())).toEqual([52, 54, 56, 58, 60]);
  alarm(NOW + 52_000, 'chime', 30);
  expect(audio.voices().filter((v) => v.from >= 52)).toHaveLength(20);
});

test('a tap or a key while it rings stops it; one before the end does nothing to it', () => {
  const audio = stubAudio();
  getAudioContext();
  alarm(NOW + 1000, 'chime', 10);
  act(() => void fireEvent.pointerDown(document.body));
  expect(audio.voices().some((v) => v.cancelled)).toBe(false);
  audio.context.currentTime = 11.5;
  act(() => void fireEvent.pointerDown(document.body));
  expect(audio.voices().every((v) => v.cancelled)).toBe(true);
  // Stopped for good: seen again, it does not ring again.
  comeBack();
  expect(audio.voices()).toHaveLength(5);

  const keyed = stubAudio();
  resetAudioContextForTest();
  getAudioContext();
  alarm(NOW, 'chime', 10);
  act(() => void fireEvent.keyDown(document.body, { key: 'a' }));
  expect(keyed.voices().every((v) => v.cancelled)).toBe(true);
});

test('never: it rings on, set ahead a stretch at a time, until a tap', () => {
  const audio = stubAudio();
  getAudioContext();
  alarm(NOW + 1000, 'pulse', 0);
  // 1.25 s apart, two tones a sound: 120 s ahead, then more before it runs out.
  const sounds = () => audio.voices().filter((v) => !v.cancelled).length / 2;
  expect(sounds()).toBe(96);
  audio.context.currentTime = 10 + 60;
  act(() => void vi.advanceTimersByTime(EXTEND_MS));
  expect(sounds()).toBe(192);
  act(() => void fireEvent.pointerDown(document.body));
  expect(sounds()).toBe(0);
  audio.context.currentTime = 10 + 400;
  act(() => void vi.advanceTimersByTime(EXTEND_MS * 4));
  expect(sounds()).toBe(0);
});

test('never, with a long rest: the first stretch is set at once, not left to a timer a hidden tab may hold back', () => {
  const audio = stubAudio();
  getAudioContext();
  alarm(NOW + 200_000, 'pulse', 0);
  const voices = audio.voices().filter((v) => !v.cancelled);
  expect(voices.length / 2).toBe(96);
  // Sound times count from the clock's 10 s at the start.
  expect(Math.min(...starts(voices))).toBeCloseTo(200);
});

test('never, with a late timer: what it sets next starts from now, on the beat, never in the past', () => {
  const audio = stubAudio();
  getAudioContext();
  alarm(NOW + 1000, 'pulse', 0);
  const before = audio.voices().length;
  // The tab was held back far past the stretch set: 11 + 120 s is long gone.
  audio.context.currentTime = 500;
  act(() => void vi.advanceTimersByTime(EXTEND_MS));
  const added = audio.voices().slice(before);
  expect(added.length).toBeGreaterThan(0);
  // Sound times count from the clock's 10 s at the start: now is 490 on them, the first sound was at 1.
  const first = Math.min(...starts(added));
  expect(first).toBeGreaterThanOrEqual(490);
  // On the beat: a whole number of 1.25 s periods after the first sound.
  expect(((first - 1) / 1.25) % 1).toBeCloseTo(0);
});
