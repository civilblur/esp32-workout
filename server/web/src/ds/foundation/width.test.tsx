import { render, screen } from '@testing-library/react';
import { setTestWidth } from '../../../test/setup';
import { SbWidthProvider, useSbWidth } from './width';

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
