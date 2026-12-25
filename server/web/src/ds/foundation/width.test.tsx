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

test('without a provider it is wide', () => {
  setTestWidth(390);
  render(<Probe />);
  expect(screen.getByText('wide')).toBeInTheDocument();
});
