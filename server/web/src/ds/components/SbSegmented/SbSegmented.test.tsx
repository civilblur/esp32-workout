import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { useState } from 'react';
import { SbSegmented } from './SbSegmented';

type Range = '4w' | '12w' | '6m';

const options: { value: Range; label: string; disabled?: boolean }[] = [
  { value: '4w', label: '4W' },
  { value: '12w', label: '12W' },
  { value: '6m', label: '6M' },
];

function Held({ onValueChange }: { onValueChange: (value: Range) => void }) {
  const [value, setValue] = useState<Range>('12w');
  return (
    <SbSegmented
      label="Range"
      options={options}
      value={value}
      onValueChange={(next) => {
        setValue(next);
        onValueChange(next);
      }}
    />
  );
}

test('segmented moves with arrow keys', async () => {
  const onValueChange = vi.fn();
  render(<Held onValueChange={onValueChange} />);
  await userEvent.tab();
  expect(screen.getByRole('radio', { name: '12W' })).toHaveFocus(); // one tab stop: the chosen one
  await userEvent.keyboard('{ArrowRight}');
  expect(onValueChange).toHaveBeenLastCalledWith('6m');
  expect(screen.getByRole('radio', { name: '6M' })).toBeChecked();
  expect(screen.getByRole('radio', { name: '6M' })).toHaveFocus();
  await userEvent.keyboard('{ArrowLeft}{ArrowLeft}');
  expect(onValueChange).toHaveBeenLastCalledWith('4w');
});

test('a named radio group with one chosen segment', async () => {
  const onValueChange = vi.fn();
  render(<SbSegmented label="Range" options={options} value="12w" onValueChange={onValueChange} />);
  const group = screen.getByRole('radiogroup', { name: 'Range' });
  expect(group).toHaveAttribute('data-component', 'SbSegmented');
  expect(group).toHaveClass('w-fit');
  expect(screen.getByRole('radio', { name: '12W' })).toBeChecked();
  expect(screen.getByRole('radio', { name: '12W' }).closest('label')).toHaveAttribute('data-selected', 'true');
  expect(screen.getByRole('radio', { name: '4W' }).closest('label')).toHaveClass('sb-state-layer');
  await userEvent.click(screen.getByText('4W'));
  expect(onValueChange).toHaveBeenCalledWith('4w');
});

test('full width, a disabled option, and two groups that do not share a choice', async () => {
  const onValueChange = vi.fn();
  const withOff = options.map((option) => (option.value === '6m' ? { ...option, disabled: true } : option));
  render(
    <>
      <SbSegmented label="A" width="full" options={withOff} value="12w" onValueChange={onValueChange} />
      <SbSegmented label="B" options={options} value="4w" onValueChange={() => {}} />
    </>,
  );
  expect(screen.getByRole('radiogroup', { name: 'A' })).toHaveClass('w-full');
  const [first] = screen.getAllByRole('radio', { name: '6M' });
  expect(first).toBeDisabled();
  expect(first!.closest('label')).toHaveAttribute('data-disabled', 'true');
  await userEvent.click(first!);
  expect(onValueChange).not.toHaveBeenCalled();
  expect(screen.getAllByRole('radio', { checked: true })).toHaveLength(2);
});
