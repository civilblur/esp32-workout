import { render, screen } from '@testing-library/react';
import { createRef } from 'react';
import { SbCard } from './SbCard';

test('a titled card is a section named by its heading', () => {
  render(
    <SbCard title="Training" description="What counts" action={<button type="button">ADD</button>}>
      body
    </SbCard>,
  );
  const region = screen.getByRole('region', { name: 'Training' });
  expect(region.tagName).toBe('SECTION');
  expect(region).toHaveAttribute('data-component', 'SbCard');
  expect(screen.getByRole('heading', { level: 2, name: 'Training' })).toBeInTheDocument();
  expect(region).toHaveTextContent('TrainingWhat countsADDbody');
});

test('cut by default; without a title there is no header', () => {
  const { container } = render(<SbCard>body</SbCard>);
  expect(container.querySelector('[data-component="SbSurface"]')).toHaveAttribute('data-cut', 'true');
  expect(container.querySelector('[data-part="header"]')).toBeNull();
  expect(container.firstElementChild).not.toHaveAttribute('aria-labelledby');
});

test('cut off, as a div; the root takes className, ref and attributes', () => {
  const ref = createRef<HTMLElement>();
  const { container } = render(
    <SbCard as="div" cut={false} className="own" id="c" ref={ref}>
      body
    </SbCard>,
  );
  const root = container.firstElementChild;
  expect(root?.tagName).toBe('DIV');
  expect(root).toHaveClass('own');
  expect(root).toHaveAttribute('id', 'c');
  expect(ref.current).toBe(root);
  expect(container.querySelector('[data-component="SbSurface"]')).not.toHaveAttribute('data-cut');
});
