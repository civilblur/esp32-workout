/** The rest alarms, synthesized with Web Audio (ruling W12): no audio files. */
import { REST_ALARMS, type RestAlarm } from '../../../model/records';

export { REST_ALARMS };

interface ParamLike {
  setValueAtTime(value: number, at: number): unknown;
  exponentialRampToValueAtTime(value: number, at: number): unknown;
}
export interface OscillatorLike {
  type: string;
  frequency: { value: number };
  connect(node: unknown): unknown;
  start(at: number): void;
  stop(at: number): void;
}
export interface GainLike {
  gain: ParamLike;
  connect(node: unknown): unknown;
}
export interface AudioLike {
  currentTime: number;
  /** `running` while sound can be heard; the page's clock stands still in any other. */
  state?: string;
  destination: unknown;
  createOscillator(): OscillatorLike;
  createGain(): GainLike;
}

/** One oscillator: when it starts and how long it sounds, in seconds; `fade` dies away, else it holds and stops. */
interface Tone {
  wave: 'sine' | 'triangle' | 'square';
  hz: number;
  at: number;
  lasts: number;
  gain: number;
  fade?: true;
}

const FAINT = 0.001;

const fading = (hz: number, gain: number, lasts: number): Tone => ({ wave: 'sine', hz, at: 0, lasts, gain, fade: true });

const RECIPES: Record<RestAlarm, Tone[]> = {
  off: [],
  chime: [fading(1046.5, 0.3, 1.2)],
  pulse: [0, 0.3].map((at): Tone => ({ wave: 'triangle', hz: 660, at, lasts: 0.15, gain: 0.25 })),
  bell: [fading(523.25, 0.3, 2), fading(1318.5, 0.15, 2)],
  triple_beep: [0, 0.2, 0.4].map((at): Tone => ({ wave: 'square', hz: 880, at, lasts: 0.1, gain: 0.15 })),
};

export function playRestAlarm(kind: RestAlarm, ctx: AudioLike): void {
  scheduleRestAlarm(kind, ctx, 0);
}

/** The alarm `inS` seconds from now on the audio clock. Returns what stops its tones, sounding or still to come. */
export function scheduleRestAlarm(kind: RestAlarm, ctx: AudioLike, inS: number): () => void {
  const oscillators = RECIPES[kind].map((tone) => {
    const from = ctx.currentTime + inS + tone.at;
    const to = from + tone.lasts;
    const oscillator = ctx.createOscillator();
    const envelope = ctx.createGain();
    oscillator.type = tone.wave;
    oscillator.frequency.value = tone.hz;
    envelope.gain.setValueAtTime(tone.gain, from);
    if (tone.fade) envelope.gain.exponentialRampToValueAtTime(FAINT, to);
    else envelope.gain.setValueAtTime(0, to);
    oscillator.connect(envelope);
    envelope.connect(ctx.destination);
    oscillator.start(from);
    oscillator.stop(to);
    return oscillator;
  });
  // A second `stop` replaces the first: a tone stopped before its start never sounds.
  return () => oscillators.forEach((oscillator) => oscillator.stop(ctx.currentTime));
}

let shared: AudioContext | null = null;

/** Told when the shared context is made, and each time it starts or stops running. */
const listeners = new Set<() => void>();
const tell = () => listeners.forEach((listener) => listener());

export function subscribeAudio(listener: () => void): () => void {
  listeners.add(listener);
  return () => void listeners.delete(listener);
}

/** The shared context once one is made: asking makes none. */
export function peekAudioContext(): AudioLike | null {
  return shared;
}

/** Made on the first ask, which a tap makes: a browser keeps a context made any other way silent. */
export function getAudioContext(): AudioLike | null {
  if (typeof AudioContext === 'undefined') return null;
  if (shared === null) {
    shared = new AudioContext();
    shared.addEventListener?.('statechange', tell);
    tell();
  }
  // A phone suspends it (iOS: `interrupted`) in the background. A resume without a tap just stays pending.
  const state: string = shared.state;
  if (state === 'suspended' || state === 'interrupted') void shared.resume().then(tell, () => {});
  return shared;
}

export function resetAudioContextForTest(): void {
  shared = null;
}
