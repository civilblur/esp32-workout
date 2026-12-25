import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef } from 'react';
import { SbIconButton } from './SbIconButton';

test('SbIconButton has its label as name', async () => {
  const onClick = vi.fn();
  render(<SbIconButton icon="close" label="Remove" onClick={onClick} />);
  const button = screen.getByRole('button', { name: 'Remove' });
  expect(button).toHaveAttribute('type', 'button');
  expect(button).toHaveAttribute('data-component', 'SbIconButton');
  expect(button).toHaveAttribute('data-variant', 'ghost');
  expect(button).toHaveClass('sb-state-layer');
  expect(button.querySelector('svg')).toHaveAttribute('aria-hidden', 'true');
  await userEvent.click(button);
  await userEvent.keyboard('{Enter}');
  expect(onClick).toHaveBeenCalledTimes(2);
});

test('a disabled one does not; variant, className and ref reach the button', async () => {
  const onClick = vi.fn();
  const ref = createRef<HTMLButtonElement>();
  render(<SbIconButton icon="up" label="Up" variant="secondary" disabled onClick={onClick} className="own" ref={ref} />);
  expect(ref.current).toBeDisabled();
  expect(ref.current).toHaveClass('own');
  expect(ref.current).toHaveAttribute('data-variant', 'secondary');
  await userEvent.click(screen.getByRole('button'));
  expect(onClick).not.toHaveBeenCalled();
});
