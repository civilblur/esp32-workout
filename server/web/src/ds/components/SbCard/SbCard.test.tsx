import { readFileSync } from 'node:fs';
import { join } from 'node:path';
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

test("its body is the bounds a popover in it stays inside (data-bounds), padding and all", () => {
  const { container } = render(<SbCard>body</SbCard>);
  expect(container.querySelector('[data-part="body"]')).toHaveAttribute('data-bounds');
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

test('the header centres its title on the action', () => {
  const { container } = render(<SbCard title="T" action="A" />);
  expect(container.querySelector('[data-part="header"]')).toHaveClass('items-center');
});

test('a plain row in a card has no mark space, and only the card\'s own body is padded', () => {
  const css = readFileSync(join(import.meta.dirname, 'SbCard.css'), 'utf8');
  expect(css).toMatch(/:not\(\[data-interactive\], \[data-selected\]\) \{\s*padding-inline: 0;\s*border-inline-start: 0;/);
  expect(css).not.toContain('[data-component="SbCard"] [data-part="body"]');
});

test("bodyPy 'none' runs a card's rows to its own lines, which replace the rows' outer ones", () => {
  const { container } = render(<SbCard bodyPy="none">rows</SbCard>);
  expect(container.firstElementChild).toHaveAttribute('data-body-py', 'none');
  const css = readFileSync(join(import.meta.dirname, 'SbCard.css'), 'utf8');
  expect(css).toMatch(/\[data-body-py="none"\][^{]*\[data-part="body"\][^{]*\{\s*padding-block: 0;/);
  expect(css).toMatch(/li:first-child > \[data-component="SbListRow"\] \{\s*border-top-width: 0;/);
  expect(css).toMatch(/li:last-child > \[data-component="SbListRow"\] \{\s*border-bottom-width: 0;/);
});

test('sticky: the header stays at the top of the scroller, opaque, while the body scrolls under it', () => {
  const { container } = render(
    <SbCard title="Exercises" sticky>
      rows
    </SbCard>,
  );
  expect(container.firstElementChild).toHaveAttribute('data-sticky', 'true');
  const css = readFileSync(join(import.meta.dirname, 'SbCard.css'), 'utf8');
  expect(css).toMatch(/\[data-sticky\][^{]*\[data-part="header"\] \{\s+position: sticky;\s+top: 0;/);
  expect(css).toContain('background-color: rgb(var(--sb-color-surface));');
});
