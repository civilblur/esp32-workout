import { act, renderHook } from '@testing-library/react';

import { backlightPowerPct, dimOpacity, lightPct, screenPct, useWebDimming } from './webDimming';

test("a light's level as the board reads it: off 0, on without a brightness 100, else none", () => {
  expect(lightPct('off', null)).toBe(0);
  expect(lightPct('on', undefined)).toBe(100);
  expect(lightPct('on', 255)).toBe(100);
  expect(lightPct('on', 1)).toBe(1); // at least 1 while on
  expect(lightPct('on', 89)).toBe(35);
  expect(lightPct('unavailable', 200)).toBeNull();
});

test("the screen's level: the board's rule with the ceiling at 100 % and the floor at 10 %, by day", () => {
  // LightFollow.dc.html's sample with the web's floor: light 35 % of a strongest 70 % is half way, 55 %.
  expect(screenPct(35, 70)).toBe(55);
  expect(screenPct(70, 70)).toBe(100);
  expect(screenPct(100, 70)).toBe(100);
  expect(screenPct(1, 70)).toBe(10);
  // Off by day gives the brightness: no dimming.
  expect(screenPct(0, 70)).toBe(100);
});

test("the layer's opacity follows esp32-music-display's backlight curve", () => {
  expect(backlightPowerPct(100)).toBe(100);
  expect(backlightPowerPct(5)).toBe(5);
  expect(backlightPowerPct(0)).toBe(0);
  expect(dimOpacity(100)).toBe(0);
  // 10 %: about 5 % of the power, seen as about a quarter of full.
  expect(dimOpacity(10)).toBeCloseTo(0.74, 2);
  expect(dimOpacity(55)).toBeGreaterThan(0.3);
  expect(dimOpacity(55)).toBeLessThan(dimOpacity(10));
});

test('THIS SCREEN is kept in the browser, off by default', () => {
  localStorage.clear();
  const { result } = renderHook(() => useWebDimming());
  expect(result.current[0]).toBe(false);
  act(() => result.current[1](true));
  expect(result.current[0]).toBe(true);
  expect(localStorage.getItem('workout.dimWithLight')).toBe('on');
  act(() => result.current[1](false));
  expect(result.current[0]).toBe(false);
  expect(localStorage.getItem('workout.dimWithLight')).toBeNull();
});

test("another tab's choice is followed at once (the storage event)", () => {
  localStorage.clear();
  const { result } = renderHook(() => useWebDimming());
  act(() => result.current[1](false));
  expect(result.current[0]).toBe(false);
  // The other tab writes the key; this one only hears the event.
  localStorage.setItem('workout.dimWithLight', 'on');
  act(() => {
    window.dispatchEvent(new StorageEvent('storage', { key: 'workout.dimWithLight', newValue: 'on' }));
  });
  expect(result.current[0]).toBe(true);
  localStorage.removeItem('workout.dimWithLight');
  act(() => {
    window.dispatchEvent(new StorageEvent('storage', { key: null }));
  });
  expect(result.current[0]).toBe(false);
  localStorage.clear();
});
