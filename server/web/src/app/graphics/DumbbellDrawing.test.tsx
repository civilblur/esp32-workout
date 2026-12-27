import { act, render } from '@testing-library/react';
import { afterEach, beforeEach, describe, expect, test, vi } from 'vitest';

import { setPrefersMotion } from '../../../test/setup';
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

describe('the plates move when the load changes', () => {
  interface Played {
    on: Element;
    keyframes: Keyframe[];
    options: KeyframeAnimationOptions;
    startTime: number | null;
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
      };
      played.push(record);
      return {
        playState: 'running',
        finished: Promise.resolve(),
        cancel: vi.fn(),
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
    expect(labels([2500]).map((label) => label.text)).toEqual(['2.5', '2.5']);
  });

  test('the same weights again play nothing', () => {
    setPrefersMotion(true);
    const { rerender } = render(drawing([2500, 500]));
    rerender(drawing([2500, 500]));
    expect(played).toEqual([]);
  });
});
