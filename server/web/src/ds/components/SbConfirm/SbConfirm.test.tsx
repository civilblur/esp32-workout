import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { useState } from 'react';
import { SbProvider } from '../../foundation/SbProvider';
import { SbConfirm, type SbConfirmProps } from './SbConfirm';

const props: SbConfirmProps = {
  open: true,
  title: 'Delete shoulder press?',
  confirmLabel: 'DELETE',
  onConfirm: () => {},
  onCancel: () => {},
};

test('confirm offers CANCEL and the action', async () => {
  const onConfirm = vi.fn();
  const onCancel = vi.fn();
  render(<SbConfirm {...props} description="The sets stay." onConfirm={onConfirm} onCancel={onCancel} />);
  const dialog = screen.getByRole('alertdialog', { name: 'Delete shoulder press?' });
  expect(dialog).toHaveAttribute('aria-modal', 'true');
  expect(dialog).toHaveAccessibleDescription('The sets stay.');
  expect(screen.getAllByRole('button').map((button) => button.textContent)).toEqual(['CANCEL', 'DELETE']); // no ×
  expect(screen.getByRole('button', { name: 'CANCEL' })).toHaveFocus(); // the safe one
  await userEvent.click(screen.getByRole('button', { name: 'DELETE' }));
  expect(onConfirm).toHaveBeenCalledTimes(1);
  await userEvent.click(screen.getByRole('button', { name: 'CANCEL' }));
  expect(onCancel).toHaveBeenCalledTimes(1);
});

test('Escape cancels and the focus returns', async () => {
  function Opener() {
    const [open, setOpen] = useState(false);
    return (
      <>
        <button type="button" onClick={() => setOpen(true)}>
          open
        </button>
        <SbConfirm {...props} open={open} onCancel={() => setOpen(false)} />
      </>
    );
  }
  render(<Opener />);
  await userEvent.click(screen.getByRole('button', { name: 'open' }));
  await userEvent.keyboard('{Escape}');
  expect(screen.queryByRole('alertdialog')).toBeNull();
  expect(screen.getByRole('button', { name: 'open' })).toHaveFocus();
});

test('no description, and CANCEL in the product wording', () => {
  render(
    <SbProvider messages={{ confirm: { cancel: 'NO' } }}>
      <SbConfirm {...props} />
    </SbProvider>,
  );
  expect(screen.getByRole('alertdialog')).not.toHaveAttribute('aria-describedby');
  expect(screen.getByRole('button', { name: 'NO' })).toBeInTheDocument();
});

test('busy: the action is busy and does not run again', async () => {
  const onConfirm = vi.fn();
  render(<SbConfirm {...props} busy onConfirm={onConfirm} />);
  const action = screen.getByRole('button', { name: 'DELETE' });
  expect(action).toHaveAttribute('aria-busy', 'true');
  await userEvent.click(action);
  expect(onConfirm).not.toHaveBeenCalled();
});
