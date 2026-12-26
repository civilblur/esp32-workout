import { render } from '@testing-library/react';

import { SbProvider } from '../../ds';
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

test.each([
  [[2500, 500, 500]],
  [[500, 500, 500, 500]],
  [[1250, 1250, 1250]],
  [[2500, 1250, 500]],
])('no two plate labels on one line touch (%j)', (side) => {
  const drawn = labels(side);
  expect(drawn).toHaveLength(side.length * 2);
  for (const a of drawn) {
    for (const b of drawn) {
      if (a !== b && a.y === b.y) expect(Math.abs(a.x - b.x)).toBeGreaterThanOrEqual(room(a.text, b.text));
    }
  }
});

test("labels that have room keep the mockup's one line", () => {
  expect(labels([2500]).map((label) => label.y)).toEqual([186, 186]);
});
