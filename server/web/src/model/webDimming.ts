/**
 * GLOSSARY "Web relative brightness" (owner 2026-12-29): a browser can't set the screen's brightness, so a black layer
 * over the whole page dims it, as dark as the board's backlight curve makes the same level look. The level is the
 * board's relative brightness rule (`display::to_relative_pct`) with the ceiling at 100 % and the default screen floor
 * (10 %); by day only (the web has no sleep hours): a light that is off gives 100 %. Per browser, off by default, kept
 * in the browser (no record, no SAVE).
 */
import { useCallback, useSyncExternalStore } from 'react';

const KEY = 'workout.dimWithLight';
const FLOOR_PCT = 10;
const CEILING_PCT = 100;
const STEP_PCT = 5;
/** esp32-music-display's backlight curve (`board/model/backlight_curve.h`). */
const CURVE_GAMMA = 2.2;
const CURVE_LOWEST_PCT = 5;

const listeners = new Set<() => void>();

function readOn(): boolean {
  try {
    return globalThis.localStorage?.getItem(KEY) === 'on';
  } catch {
    return false;
  }
}

function writeOn(on: boolean) {
  try {
    if (on) globalThis.localStorage?.setItem(KEY, 'on');
    else globalThis.localStorage?.removeItem(KEY);
  } catch {
    // A browser that keeps nothing: on for this page only.
  }
  memory = on;
  listeners.forEach((listener) => listener());
}

let memory: boolean | null = null;
const snapshot = () => memory ?? readOn();
/** Another tab of this browser changed the choice: read it again (THIS SCREEN is the browser's, code review 2026-12-30). */
const onStorage = (event: StorageEvent) => {
  if (event.key !== KEY && event.key !== null) return;
  memory = null;
  listeners.forEach((listener) => listener());
};
const subscribe = (listener: () => void) => {
  if (listeners.size === 0) globalThis.addEventListener?.('storage', onStorage);
  listeners.add(listener);
  return () => {
    listeners.delete(listener);
    if (listeners.size === 0) globalThis.removeEventListener?.('storage', onStorage);
  };
};

/** THIS SCREEN's choice, and its setter (at once). */
export function useWebDimming(): [boolean, (on: boolean) => void] {
  const on = useSyncExternalStore(subscribe, snapshot, () => false);
  return [on, useCallback((next: boolean) => writeOn(next), [])];
}

/**
 * A light's state as Home Assistant reports it (`to_light_reading`): its level 0–100 (0 off, on without a brightness
 * 100), or `null` while it says nothing usable (unavailable, unknown).
 */
export function lightPct(state: string, brightness: unknown): number | null {
  if (state === 'off') return 0;
  if (state !== 'on') return null;
  if (typeof brightness !== 'number' || !Number.isFinite(brightness)) return 100;
  return Math.max(1, Math.round((Math.min(Math.max(brightness, 0), 255) / 255) * 100));
}

/** The screen's level for the light's (`to_relative_pct` by day, ceiling 100 %, floor 10 %). */
export function screenPct(light: number, strongestPct: number): number {
  if (light <= 0) return CEILING_PCT;
  const strongest = strongestPct >= 1 && strongestPct <= 100 ? strongestPct : 70;
  const exact = FLOOR_PCT + Math.min(1, light / strongest) * (CEILING_PCT - FLOOR_PCT);
  return Math.min(Math.max(Math.round(exact / STEP_PCT) * STEP_PCT, FLOOR_PCT), CEILING_PCT);
}

/** The LED's power for a level (`to_backlight_power_pct`). */
export function backlightPowerPct(level: number): number {
  if (level <= 0) return 0;
  if (level < CURVE_LOWEST_PCT) return level;
  return CURVE_LOWEST_PCT + (100 - CURVE_LOWEST_PCT) * ((level - CURVE_LOWEST_PCT) / (100 - CURVE_LOWEST_PCT)) ** CURVE_GAMMA;
}

/**
 * The black layer's opacity that makes the page look as the board at `level` does: the eye sees the LED's power on
 * the same 2.2 curve, and a black layer over the page scales what the page shows in that same (gamma) space.
 */
export function dimOpacity(level: number): number {
  const seen = (backlightPowerPct(level) / 100) ** (1 / CURVE_GAMMA);
  return Math.round((1 - seen) * 1000) / 1000;
}
