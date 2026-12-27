/** An `AudioLike` that writes down what each oscillator was asked to do. */
import type { AudioLike } from './sounds';

type GainStep = [op: 'set' | 'ramp', value: number, at: number];

export interface Voice {
  type: string;
  hz: number;
  from: number;
  to: number;
  gain: GainStep[];
  /** Stopped again, before its own end. */
  cancelled?: true;
}

export function fakeAudio(currentTime = 0) {
  const oscillators: (Omit<Voice, 'gain'> & { out: unknown })[] = [];
  const gains = new Map<unknown, GainStep[]>();
  const destination = {};
  // Times from `currentTime`, without the float's tail.
  const since = (at: number) => Math.round((at - currentTime) * 1000) / 1000;
  const context: AudioLike = {
    currentTime,
    destination,
    createOscillator() {
      const voice: (typeof oscillators)[number] = { type: 'sine', hz: 440, from: NaN, to: NaN, out: null };
      oscillators.push(voice);
      return {
        set type(type: string) {
          voice.type = type;
        },
        frequency: {
          set value(hz: number) {
            voice.hz = hz;
          },
        },
        connect: (node: unknown) => {
          voice.out = node;
        },
        start: (at: number) => {
          voice.from = since(at);
        },
        stop: (at: number) => {
          if (Number.isNaN(voice.to)) voice.to = since(at);
          else voice.cancelled = true;
        },
      };
    },
    createGain() {
      const steps: GainStep[] = [];
      const node = {
        gain: {
          setValueAtTime: (value: number, at: number) => {
            steps.push(['set', value, since(at)]);
          },
          exponentialRampToValueAtTime: (value: number, at: number) => {
            steps.push(['ramp', value, since(at)]);
          },
        },
        connect: (to: unknown) => {
          if (to === destination) gains.set(node, steps);
        },
      };
      return node;
    },
  };
  /** Only what reaches the speakers. */
  const voices = (): Voice[] =>
    oscillators.flatMap(({ out, ...voice }) => {
      const gain = gains.get(out);
      return gain ? [{ ...voice, gain }] : [];
    });
  return { context, voices };
}
