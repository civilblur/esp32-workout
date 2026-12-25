import { render, screen } from '@testing-library/react';
import { createRef } from 'react';
import { SbBox } from './SbBox';

test('SbBox renders the element with resolved classes', () => {
  const { container } = render(
    <SbBox as="section" p="md" gap="sm" direction="row">
      x
    </SbBox>,
  );
  const section = container.querySelector('section');
  expect(section).toHaveAttribute('data-component', 'SbBox');
  expect(section).toHaveClass('p-sb-md', 'gap-sb-sm', 'flex', 'flex-row');
});

test('a plain box is a div without classes', () => {
  const { container } = render(<SbBox>x</SbBox>);
  expect(container.firstElementChild?.tagName).toBe('DIV');
  expect(container.firstElementChild).not.toHaveAttribute('class');
});

test('margin, dimension and layout props become classes, not attributes; className comes last', () => {
  const ref = createRef<HTMLDivElement>();
  render(
    <SbBox ref={ref} mt="xs" width="full" grow maxWidth="page" align="center" justify="between" wrap className="own">
      x
    </SbBox>,
  );
  expect(ref.current).toHaveClass('mt-sb-xs', 'w-full', 'grow', 'max-w-sb-page', 'items-center', 'flex-wrap');
  expect(ref.current?.className.endsWith(' own')).toBe(true);
  expect(ref.current?.getAttributeNames().sort()).toEqual(['class', 'data-component']);
});

test('the element takes its own attributes', () => {
  const onSubmit = vi.fn((event: { preventDefault(): void }) => event.preventDefault());
  render(
    <SbBox as="form" aria-label="f" noValidate onSubmit={onSubmit}>
      <button type="submit">go</button>
    </SbBox>,
  );
  screen.getByRole('button').click();
  expect(onSubmit).toHaveBeenCalledTimes(1);
  expect(screen.getByRole('form', { name: 'f' })).toHaveAttribute('novalidate');
});
