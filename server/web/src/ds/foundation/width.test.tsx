import { render, screen } from '@testing-library/react';
import { setTestWidth } from '../../../test/setup';
import { SbWidthProvider, useSbFits, useSbWidth } from './width';

function Probe() {
  return <p>{useSbWidth()}</p>;
}

const show = () =>
  render(
    <SbWidthProvider className="own">
      <Probe />
    </SbWidthProvider>,
  );

test('width provider reports wide at 1280', () => {
  show();
  expect(screen.getByText('wide')).toBeInTheDocument();
  expect(screen.getByText('wide').parentElement).toHaveClass('own');
});

test.each([
  [599, 'phone'],
  [600, 'medium'],
  [899, 'medium'],
  [900, 'wide'],
])('at %i px it is %s', (px, width) => {
  show();
  setTestWidth(px);
  expect(screen.getByText(width)).toBeInTheDocument();
});

test('without a provider it follows the viewport', () => {
  setTestWidth(390);
  render(<Probe />);
  expect(screen.getByText('phone')).toBeInTheDocument();
  setTestWidth(600);
  expect(screen.getByText('medium')).toBeInTheDocument();
  setTestWidth(900);
  expect(screen.getByText('wide')).toBeInTheDocument();
});

test('the first paint takes the element\'s own width, not the window\'s', () => {
  // No observer report: what is left is the measurement before the first paint.
  vi.spyOn(ResizeObserver.prototype, 'observe').mockImplementation(() => {});
  vi.spyOn(HTMLElement.prototype, 'getBoundingClientRect').mockReturnValue({ width: 416 } as DOMRect);
  show();
  expect(screen.getByText('phone')).toBeInTheDocument();
  vi.restoreAllMocks();
});

test('a report of no width (hidden, or not laid out yet) keeps the width', () => {
  show();
  setTestWidth(0);
  expect(screen.getByText('wide')).toBeInTheDocument();
  setTestWidth(390);
  expect(screen.getByText('phone')).toBeInTheDocument();
});

test.each([
  // A scrollbar that comes and goes with the layout narrows the element by 15 px, around each threshold.
  [908, 893, 'wide', 'medium'],
  [604, 589, 'medium', 'phone'],
])('widths alternating around a threshold (%i, %i px) switch once and stay: no flip-flop', (over, under, wider, narrower) => {
  setTestWidth(over);
  show();
  expect(screen.getByText(wider)).toBeInTheDocument();
  const seen: string[] = [];
  for (let round = 0; round < 6; round++) {
    setTestWidth(round % 2 === 0 ? under : over);
    seen.push(screen.getByText(/^(phone|medium|wide)$/).textContent!);
  }
  expect(seen).toEqual(Array(6).fill(narrower));
});

test('going up to a wider size takes the threshold and a margin; going down takes the threshold', () => {
  setTestWidth(893);
  show();
  expect(screen.getByText('medium')).toBeInTheDocument();
  setTestWidth(915);
  expect(screen.getByText('medium')).toBeInTheDocument();
  setTestWidth(916);
  expect(screen.getByText('wide')).toBeInTheDocument();
  setTestWidth(900);
  expect(screen.getByText('wide')).toBeInTheDocument();
  setTestWidth(899);
  expect(screen.getByText('medium')).toBeInTheDocument();
});

function Split() {
  const { ref, fits } = useSbFits(856);
  return <div ref={ref}>{fits === null ? 'not measured' : fits ? 'side by side' : 'panel'}</div>;
}

test('a list and its editor fit side by side from their width; under it, a panel, and back only past the margin', () => {
  setTestWidth(1280);
  render(<Split />);
  expect(screen.getByText('side by side')).toBeInTheDocument();
  setTestWidth(855);
  expect(screen.getByText('panel')).toBeInTheDocument();
  // A scrollbar's width back is not enough to put them side by side again.
  setTestWidth(870);
  expect(screen.getByText('panel')).toBeInTheDocument();
  setTestWidth(872);
  expect(screen.getByText('side by side')).toBeInTheDocument();
  setTestWidth(856);
  expect(screen.getByText('side by side')).toBeInTheDocument();
});
