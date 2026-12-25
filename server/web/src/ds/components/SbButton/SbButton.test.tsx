import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef } from 'react';
import { SbButton } from './SbButton';

test('SbButton calls onClick on a click, Enter and Space', async () => {
  const onClick = vi.fn();
  render(<SbButton label="Save" onClick={onClick} />);
  const button = screen.getByRole('button', { name: 'Save' });
  await userEvent.click(button);
  await userEvent.keyboard('{Enter}');
  await userEvent.keyboard(' ');
  expect(onClick).toHaveBeenCalledTimes(3);
});

test('secondary, md, auto and type button by default, with the state layer', () => {
  render(<SbButton label="Save" />);
  const button = screen.getByRole('button');
  expect(button).toHaveAttribute('type', 'button');
  expect(button).toHaveAttribute('data-component', 'SbButton');
  expect(button).toHaveAttribute('data-variant', 'secondary');
  expect(button).toHaveAttribute('data-size', 'md');
  expect(button).toHaveClass('sb-state-layer', 'w-auto');
  expect(button).not.toHaveAttribute('aria-busy');
  expect(button).not.toHaveAttribute('aria-label');
  expect(button.querySelector('[data-component="SbText"]')).toHaveAttribute('data-size', 'sm');
  expect(button.querySelector('svg')).toBeNull();
});

test('variant, size, width, icon, name, className and ref reach the button', () => {
  const ref = createRef<HTMLButtonElement>();
  render(
    <SbButton
      label="Add"
      ariaLabel="Add exercise"
      variant="primary"
      size="lg"
      width="full"
      iconStart="plus"
      className="own"
      ref={ref}
    />,
  );
  const button = screen.getByRole('button', { name: 'Add exercise' });
  expect(ref.current).toBe(button);
  expect(button).toHaveAttribute('data-variant', 'primary');
  expect(button).toHaveAttribute('data-size', 'lg');
  expect(button).toHaveClass('w-full', 'own');
  expect(button.querySelector('svg')).toHaveAttribute('data-size', 'sm');
});

test('a disabled button does not', async () => {
  const onClick = vi.fn();
  render(<SbButton label="Save" disabled onClick={onClick} />);
  expect(screen.getByRole('button')).toBeDisabled();
  expect(screen.getByRole('button')).toHaveAttribute('data-disabled', 'true');
  await userEvent.click(screen.getByRole('button'));
  expect(onClick).not.toHaveBeenCalled();
});

test('a loading button is busy and ignores clicks', async () => {
  const onClick = vi.fn();
  render(<SbButton label="Save" loading onClick={onClick} />);
  const button = screen.getByRole('button');
  expect(button).toHaveAttribute('aria-busy', 'true');
  expect(button).toHaveAttribute('data-loading', 'true');
  expect(button).toHaveAttribute('aria-disabled', 'true');
  expect(button).toBeEnabled(); // it keeps the focus it had
  await userEvent.click(button);
  await userEvent.keyboard('{Enter}');
  expect(onClick).not.toHaveBeenCalled();
});

test('a submit button submits its form, and not while loading', async () => {
  const onSubmit = vi.fn((event: { preventDefault: () => void }) => event.preventDefault());
  const form = (loading: boolean) => (
    <form onSubmit={onSubmit}>
      <input aria-label="name" />
      <SbButton label="Log in" type="submit" loading={loading} />
    </form>
  );
  const { rerender } = render(form(false));
  await userEvent.click(screen.getByRole('button'));
  expect(onSubmit).toHaveBeenCalledTimes(1);
  rerender(form(true));
  await userEvent.click(screen.getByRole('button'));
  await userEvent.type(screen.getByRole('textbox'), '{Enter}');
  expect(onSubmit).toHaveBeenCalledTimes(1);
});

test('the label stays on one line', () => {
  expect(readFileSync(join(import.meta.dirname, 'SbButton.css'), 'utf8')).toContain('white-space: nowrap;');
});
