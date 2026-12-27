import { act, render } from '@testing-library/react';
import { afterEach, beforeEach, describe, expect, test, vi } from 'vitest';

import { setPrefersMotion, setTestWidth } from '../../../test/setup';
import { durationValues, easingValues, SbProvider } from '../../ds';
import { PLATE_PHASE_MS, PLATE_RUN_MS } from '../../model/dumbbellMotion';
import { DumbbellDrawing } from './DumbbellDrawing';

/** The labels under the plates, as drawn. */
function labels(sidePlatesG: number[]) {
  const { container } = render(
    <SbProvider>
      <DumbbellDrawing handleG={1250} sidePlatesG={sidePlatesG} />
    </SbProvider>,
  );
  return [...container.querySelectorAll('text.tabular-nums')].map((text) => ({
    x: Number(text.getAttribute('x')),
    y: Number(text.getAttribute('y')),
    text: text.textContent!,
  }));
}

// About 7 units a character at 12 px, and a space between two labels.
const room = (a: string, b: string) => ((a.length + b.length) / 2) * 7 + 4;

test.each([[[2500, 500, 500]], [[500, 500, 500, 500]], [[1250, 1250, 1250]], [[2500, 1250, 500]]])(
  'no two plate labels on one line touch (%j)',
  (side) => {
    const drawn = labels(side);
    expect(drawn).toHaveLength(side.length * 2);
    for (const a of drawn) {
      for (const b of drawn) {
        if (a !== b && a.y === b.y) expect(Math.abs(a.x - b.x)).toBeGreaterThanOrEqual(room(a.text, b.text));
      }
    }
  },
);

test("labels that have room keep the mockup's one line", () => {
  expect(labels([2500]).map((label) => label.y)).toEqual([186, 186]);
});

/** The drawing's handle bracket and its label. */
function handleBracket(handleG: number, sidePlatesG: number[]) {
  const { container } = render(
    <SbProvider>
      <DumbbellDrawing handleG={handleG} sidePlatesG={sidePlatesG} />
    </SbProvider>,
  );
  const side = container.querySelector('[data-part="side-brackets"]');
  const bracket = container.querySelector('[data-part="handle-bracket"]');
  return {
    path: bracket?.querySelector('path')?.getAttribute('d'),
    pathClass: bracket?.querySelector('path')?.getAttribute('class'),
    label: bracket?.querySelector('text')?.textContent,
    sideClass: side?.getAttribute('class'),
  };
}

test('a bracket spans the grip, between the inner collars, and says what the handle weighs', () => {
  const drawn = handleBracket(1250, [2500, 1250]);
  // Under the grip (x 200 to 320), its ticks pointing up at it, as the side brackets point at their plates.
  expect(drawn.path).toBe('M200 120v4h120v-4');
  expect(drawn.pathClass).toBe(drawn.sideClass);
  expect(drawn.label).toBe('HANDLE 1.25 KG');
});

test('a bare handle has its bracket too', () => {
  const drawn = handleBracket(2000, []);
  expect(drawn.path).toBe('M200 120v4h120v-4');
  expect(drawn.label).toBe('HANDLE 2 KG');
});

describe('the plates move when the load changes', () => {
  interface Played {
    on: Element;
    keyframes: Keyframe[];
    options: KeyframeAnimationOptions;
    startTime: number | null;
    cancel: ReturnType<typeof vi.fn>;
  }
  let played: Played[] = [];

  beforeEach(() => {
    played = [];
    // jsdom has no Web Animations: each call is noted with what it plays.
    Element.prototype.animate = function animate(this: Element, keyframes, options) {
      const record: Played = {
        on: this,
        keyframes: keyframes as Keyframe[],
        options: options as KeyframeAnimationOptions,
        startTime: null,
        cancel: vi.fn(),
      };
      played.push(record);
      return {
        playState: 'running',
        finished: Promise.resolve(),
        cancel: record.cancel,
        set startTime(value: number | null) {
          record.startTime = value;
        },
      } as unknown as Animation;
    };
  });
  afterEach(() => {
    delete (Element.prototype as Partial<Element>).animate;
  });

  const drawing = (sidePlatesG: number[]) => (
    <SbProvider>
      <DumbbellDrawing handleG={1250} sidePlatesG={sidePlatesG} />
    </SbProvider>
  );
  const plateIds = (container: HTMLElement) => [
    ...new Set([...container.querySelectorAll('[data-plate]')].map((g) => g.getAttribute('data-plate'))),
  ];

  test("the run is the device's: 300 ms, off in the first half, on in the second, its ease-out", () => {
    expect([PLATE_RUN_MS, PLATE_PHASE_MS]).toEqual([durationValues.medium, durationValues.short]);
    expect(easingValues.settle).toEqual([0.33, 1, 0.68, 1]);
  });

  test('opening shows the load at once; a heavier one slides its new plate on from the end', () => {
    setPrefersMotion(true);
    const { container, rerender } = render(drawing([2500, 500]));
    expect(played).toEqual([]);
    const before = plateIds(container);
    rerender(drawing([2500, 500, 500]));
    // The plates that stay keep their elements; the new one waits, then slides in and fades in (both copies).
    const after = plateIds(container);
    expect(after.slice(0, 2)).toEqual(before);
    const added = played.filter((p) => p.on.getAttribute('data-plate') === after[2]);
    expect(added).toHaveLength(2);
    const [left, right] = added;
    expect(left!.options).toMatchObject({
      delay: 150,
      duration: 150,
      fill: 'backwards',
      easing: 'cubic-bezier(0.33, 1, 0.68, 1)',
    });
    expect(left!.keyframes).toEqual([
      { transform: 'translateX(-24px)', opacity: 0 },
      { transform: 'translateX(0px)', opacity: 1 },
    ]);
    expect(right!.keyframes[0]).toEqual({ transform: 'translateX(24px)', opacity: 0 }); // mirrored
    expect(left!.startTime).not.toBeNull();
    // Nothing else moves but the shaft's ends and lines, out then in.
    const shaft = played.filter((p) => p.on.getAttribute('data-part')?.startsWith('shaft'));
    expect(shaft).toHaveLength(4);
    expect(shaft[0]!.keyframes.map((k) => k.offset)).toEqual([0, 0.5, 1]);
    expect(played).toHaveLength(6);
  });

  test('a lighter load: the outer plate slides off and fades in the first half, and goes after the run', async () => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'performance'] });
    try {
      setPrefersMotion(true);
      const { container, rerender } = render(drawing([2500, 500, 500]));
      const outer = plateIds(container)[2];
      rerender(drawing([2500, 500]));
      const off = played.filter((p) => p.on.getAttribute('data-plate') === outer);
      expect(off[0]!.options).toMatchObject({ delay: 0, duration: 150 });
      expect(off[0]!.keyframes).toEqual([
        { transform: 'translateX(24px)', opacity: 1 },
        { transform: 'translateX(0px)', opacity: 0 },
      ]);
      // Still drawn (faded) until the run is over, then gone.
      expect(container.querySelectorAll(`[data-plate="${outer}"]`)).toHaveLength(2);
      await act(async () => {
        vi.advanceTimersByTime(400);
      });
      expect(container.querySelectorAll(`[data-plate="${outer}"]`)).toHaveLength(0);
      expect(container.querySelectorAll('[data-plate]')).toHaveLength(4);
    } finally {
      vi.useRealTimers();
    }
  });

  test('with reduced motion the new load shows at once and nothing plays', () => {
    const { container, rerender } = render(drawing([2500, 500]));
    rerender(drawing([2500, 500, 500]));
    rerender(drawing([2500]));
    expect(played).toEqual([]);
    expect(container.querySelectorAll('[data-plate]')).toHaveLength(2);
    expect([...container.querySelectorAll('[data-plate] text')].map((text) => text.textContent)).toEqual([
      '2.5',
      '2.5',
    ]);
  });

  /** Runs `body` with the clock and timers in the test's hands (the run's start is `performance.now()`). */
  async function withClock(body: () => Promise<void> | void) {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'performance'] });
    try {
      await body();
    } finally {
      vi.useRealTimers();
    }
  }
  const advance = (ms: number) =>
    act(async () => {
      vi.advanceTimersByTime(ms);
    });
  const ofPlate = (id: string | null | undefined) => played.filter((p) => p.on.getAttribute('data-plate') === id);

  test('a new load mid-run cuts the old run off and starts the new one from what is shown, at its tap', () =>
    withClock(async () => {
      setPrefersMotion(true);
      const { container, rerender } = render(drawing([2500, 500, 500]));
      const [, inner, outer] = plateIds(container);
      rerender(drawing([2500, 500])); // the outer 0.5 comes off: 0–150 ms, 24 units out, fading
      const first = ofPlate(outer);
      expect(first).toHaveLength(2);
      await advance(100);
      const tap = performance.now();
      rerender(drawing([2500])); // 100 ms in: the inner 0.5 comes off too
      // The old run's animations are cancelled; the outer plate goes on from where it is shown: 100 ms into its slide
      // (ease-out: 1 − (1/3)³ of the way, so a (1/3)³ opacity left), sliding another 24 units, with both plates.
      for (const animation of first) expect(animation.cancel).toHaveBeenCalled();
      const [left, right] = ofPlate(outer).slice(2);
      expect(left!.startTime).toBe(tap);
      expect(left!.options).toMatchObject({ delay: 0, duration: 150 });
      expect(left!.keyframes[0]).toMatchObject({ transform: 'translateX(24px)' });
      expect(left!.keyframes[0]!.opacity).toBeCloseTo(1 / 27, 9);
      expect(right!.keyframes[0]).toMatchObject({ transform: 'translateX(-24px)' });
      const innerOff = ofPlate(inner);
      expect(innerOff[0]!.keyframes).toEqual([
        { transform: 'translateX(24px)', opacity: 1 },
        { transform: 'translateX(0px)', opacity: 0 },
      ]);
      await advance(400);
      expect(plateIds(container)).toHaveLength(1);
    }));

  test('closing mid-run cancels the run, and nothing happens after', () =>
    withClock(async () => {
      setPrefersMotion(true);
      const { rerender, unmount } = render(drawing([2500, 500]));
      rerender(drawing([2500, 500, 500]));
      expect(played.length).toBeGreaterThan(0);
      unmount();
      for (const animation of played) expect(animation.cancel).toHaveBeenCalled();
      await advance(400); // no settle into an unmounted drawing (console.error would fail the test)
    }));

  test('a new width mid-run replays nothing and cuts nothing off', () =>
    withClock(async () => {
      setPrefersMotion(true);
      const { rerender } = render(drawing([2500, 500]));
      rerender(drawing([2500, 500, 500]));
      const count = played.length;
      await advance(50);
      setTestWidth(390);
      expect(played).toHaveLength(count);
      for (const animation of played) expect(animation.cancel).not.toHaveBeenCalled();
    }));

  test('the same weights again play nothing', () => {
    setPrefersMotion(true);
    const { rerender } = render(drawing([2500, 500]));
    rerender(drawing([2500, 500]));
    expect(played).toEqual([]);
  });
});
