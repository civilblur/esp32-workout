/** The rest alarms, synthesized with Web Audio (ruling W12): no audio files. */
import notesJson from '../../../../../../protocol/rest-alarm-sounds.json';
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
  fade?: boolean;
}

/**
 * The notes, shared with the server, which draws the same sounds as WAV files for the Speaker rest alarm on Home
 * Assistant (`protocol/rest-alarm-sounds.json`, `server/src/slices/sounds/mod.rs`).
 */
const NOTES = notesJson as { ring_gap_s: number; faint: number; sounds: Record<Exclude<RestAlarm, 'off'>, Tone[]> };

const FAINT = NOTES.faint;

const RECIPES: Record<RestAlarm, Tone[]> = { off: [], ...NOTES.sounds };

/** How long one sound of the alarm lasts, in seconds. */
const lengthOf = (kind: RestAlarm) => Math.max(0, ...RECIPES[kind].map((tone) => tone.at + tone.lasts));

/** The pause between one sound of a ringing alarm and the next. */
const RING_GAP_S = NOTES.ring_gap_s;

/** A ringing alarm's sound starts again this many seconds after it last started. */
/** SEND TEST rings this long, never longer than ALARM STOPS AFTER (owner 2026-12-29: "keep the test short only then
 * like 3s or so, so that I don't feel the need to actually stop it"); the board's `kTestRingS`. */
export const TEST_RING_S = 3;
export const testRingS = (stopS: number) => Math.min(stopS, TEST_RING_S);
export const ringPeriodS = (kind: RestAlarm) => Math.round((lengthOf(kind) + RING_GAP_S) * 1000) / 1000;

/** The sound once, now (Settings' play button). */
export function playRestAlarm(kind: RestAlarm, ctx: AudioLike): void {
  scheduleRestAlarm(kind, ctx, 0);
}

/**
 * The alarm `inS` seconds from now on the audio clock, ringing for `forS` seconds: its sound again and again
 * (`ringPeriodS` apart), the last one cut at that end. Without `forS`, the sound once. Returns what stops its tones,
 * sounding or still to come.
 */
export function scheduleRestAlarm(kind: RestAlarm, ctx: AudioLike, inS: number, forS = lengthOf(kind)): () => void {
  const start = ctx.currentTime + inS;
  const end = start + forS;
  const period = ringPeriodS(kind);
  const tones: { tone: Tone; from: number }[] = [];
  for (let k = 0; k * period < forS; k++) {
    for (const tone of RECIPES[kind]) {
      const from = start + k * period + tone.at;
      if (from < end) tones.push({ tone, from });
    }
  }
  const oscillators = tones.map(({ tone, from }) => {
    const to = Math.min(from + tone.lasts, end);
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
