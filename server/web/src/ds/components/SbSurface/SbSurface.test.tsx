import { render, screen } from '@testing-library/react';
import { createRef } from 'react';
import { SbSurface } from './SbSurface';

test('SbSurface is outlined, uncut and unfilled by default', () => {
  const { container } = render(<SbSurface>x</SbSurface>);
  const root = container.firstElementChild;
  expect(root).toHaveAttribute('data-component', 'SbSurface');
  expect(root).toHaveAttribute('data-outline');
  expect(root).not.toHaveAttribute('data-cut');
  expect(root).toHaveAttribute('data-fill', 'none');
  expect(container.querySelector('[data-part]')).toBeNull();
});

test('SbSurface cut draws frame and face', () => {
  const { container } = render(<SbSurface cut>inside</SbSurface>);
  const frame = container.querySelector('[data-part="frame"]');
  const face = container.querySelector('[data-part="face"]');
  expect(frame).toBe(container.firstElementChild);
  expect(frame).toHaveAttribute('data-cut');
  expect(face?.parentElement).toBe(frame);
  expect(face).toHaveTextContent('inside');
});

test('outline off and a fill are attributes the stylesheet reads', () => {
  const { container } = render(
    <SbSurface outline={false} fill="accent-fade">
      x
    </SbSurface>,
  );
  expect(container.firstElementChild).not.toHaveAttribute('data-outline');
  expect(container.firstElementChild).toHaveAttribute('data-fill', 'accent-fade');
});

test('SbSurface takes an element, its attributes, className and ref', () => {
  const ref = createRef<HTMLElement>();
  render(
    <SbSurface as="section" aria-label="panel" className="own" ref={ref}>
      x
    </SbSurface>,
  );
  expect(screen.getByRole('region', { name: 'panel' })).toBe(ref.current);
  expect(ref.current).toHaveClass('own');
});
