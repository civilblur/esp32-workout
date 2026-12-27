import { getAudioContext, playRestAlarm, REST_ALARMS, scheduleRestAlarm, type AudioLike } from './sounds';
import { fakeAudio } from './fakeAudio.test-helper';

/** What one oscillator does, times counted from the context's `currentTime`. */
function played(kind: Parameters<typeof playRestAlarm>[0]) {
  const audio = fakeAudio(10);
  playRestAlarm(kind, audio.context);
  return audio.voices();
}

test('the alarms, Off first', () => {
  expect(REST_ALARMS).toEqual(['off', 'chime', 'pulse', 'bell', 'triple_beep']);
});

test('off plays nothing', () => {
  expect(played('off')).toEqual([]);
});

test('chime is one fading sine', () => {
  expect(played('chime')).toEqual([
    { type: 'sine', hz: 1046.5, from: 0, to: 1.2, gain: [['set', 0.3, 0], ['ramp', 0.001, 1.2]] },
  ]);
});

test('pulse is two triangle pulses', () => {
  const pulse = (from: number, to: number) => ({
    type: 'triangle',
    hz: 660,
    from,
    to,
    gain: [['set', 0.25, from], ['set', 0, to]],
  });
  expect(played('pulse')).toEqual([pulse(0, 0.15), pulse(0.3, 0.45)]);
});

test('bell is two fading sines', () => {
  const bell = (hz: number, gain: number) => ({
    type: 'sine',
    hz,
    from: 0,
    to: 2,
    gain: [['set', gain, 0], ['ramp', 0.001, 2]],
  });
  expect(played('bell')).toEqual([bell(523.25, 0.3), bell(1318.5, 0.15)]);
});

test('triple beep is three square beeps', () => {
  const beep = (from: number, to: number) => ({
    type: 'square',
    hz: 880,
    from,
    to,
    gain: [['set', 0.15, from], ['set', 0, to]],
  });
  expect(played('triple_beep')).toEqual([beep(0, 0.1), beep(0.2, 0.3), beep(0.4, 0.5)]);
});

test('scheduleRestAlarm starts each tone after inS', () => {
  const audio = fakeAudio(10);
  scheduleRestAlarm('triple_beep', audio.context, 52);
  expect(audio.voices().map((v) => [v.from, v.to])).toEqual([[52, 52.1], [52.2, 52.3], [52.4, 52.5]]);
});

test('what scheduleRestAlarm returns stops the tones', () => {
  const audio = fakeAudio();
  scheduleRestAlarm('bell', audio.context, 52)();
  expect(audio.voices().map((v) => v.cancelled)).toEqual([true, true]);
});

describe('the shared context', () => {
  afterEach(() => {
    vi.unstubAllGlobals();
    vi.resetModules();
  });

  test('is none without Web Audio', () => {
    vi.stubGlobal('AudioContext', undefined);
    expect(getAudioContext()).toBeNull();
  });

  test('is made once, at the first ask, and woken when suspended', async () => {
    const made: unknown[] = [];
    const resume = vi.fn(() => Promise.resolve());
    vi.stubGlobal(
      'AudioContext',
      class {
        state = 'suspended';
        resume = resume;
        constructor() {
          made.push(this);
        }
      },
    );
    vi.resetModules();
    const fresh = await import('./sounds');
    expect(made).toHaveLength(0);
    const first: AudioLike | null = fresh.getAudioContext();
    expect(fresh.getAudioContext()).toBe(first);
    expect(made).toHaveLength(1);
    expect(resume).toHaveBeenCalled();
  });
});
