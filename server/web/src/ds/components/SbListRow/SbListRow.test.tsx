import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef } from 'react';
import { SbListRow } from './SbListRow';

test('SbListRow with onClick is a button with its label', async () => {
  const onClick = vi.fn();
  render(<SbListRow label="Deadlifts" description="Back" onClick={onClick} />);
  const row = screen.getByRole('button', { name: /Deadlifts/ });
  expect(row).toHaveAttribute('type', 'button');
  expect(row).toHaveClass('sb-state-layer');
  await userEvent.click(row);
  expect(onClick).toHaveBeenCalledOnce();
});

test('with href it is a link; without either it is static', () => {
  const { container, rerender } = render(<SbListRow label="Settings" href="/settings" ariaLabel="Open settings" />);
  expect(screen.getByRole('link', { name: 'Open settings' })).toHaveAttribute('href', '/settings');
  rerender(<SbListRow label="Settings" ariaLabel="ignored" />);
  const root = container.firstElementChild;
  expect(root?.tagName).toBe('DIV');
  expect(root).not.toHaveClass('sb-state-layer');
  expect(root).not.toHaveAttribute('aria-label');
});

test('chevron and value render', () => {
  const { container } = render(
    <SbListRow label="Push" value="4 exercises" valueTone="accent" badgeLabel="NEXT" chevron start="S" end="E" />,
  );
  expect(screen.getByText('4 exercises')).toHaveClass('text-sb-accent-strong');
  expect(screen.getByText('NEXT').closest('[data-component="SbBadge"]')).not.toBeNull();
  expect(container.querySelector('[data-component="SbIcon"]')).toHaveAttribute('aria-hidden', 'true');
  expect(container.firstElementChild).toHaveTextContent('SPushNEXT4 exercisesE');
});

test('selected row has data-selected', () => {
  const { container, rerender } = render(<SbListRow label="A" selected onClick={() => {}} />);
  expect(container.firstElementChild).toHaveAttribute('data-selected', 'true');
  expect(container.firstElementChild).toHaveAttribute('aria-current', 'true');
  rerender(<SbListRow label="A" onClick={() => {}} />);
  expect(container.firstElementChild).not.toHaveAttribute('data-selected');
  expect(container.firstElementChild).not.toHaveAttribute('aria-current');
});

test('the root takes className, ref and attributes', () => {
  const ref = createRef<HTMLElement>();
  const { container } = render(<SbListRow label="A" className="own" id="r" ref={ref} />);
  expect(container.firstElementChild).toHaveClass('own');
  expect(container.firstElementChild).toHaveAttribute('id', 'r');
  expect(ref.current).toBe(container.firstElementChild);
});
