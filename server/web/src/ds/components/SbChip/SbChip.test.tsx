import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef, useState } from 'react';
import { SbChip } from './SbChip';

function Controlled({ onChange }: { onChange: (pressed: boolean) => void }) {
  const [pressed, setPressed] = useState(false);
  return (
    <SbChip
      label="Back"
      pressed={pressed}
      onPressedChange={(next) => {
        onChange(next);
        setPressed(next);
      }}
    />
  );
}

test('SbChip toggles aria-pressed through onPressedChange', async () => {
  const onChange = vi.fn();
  render(<Controlled onChange={onChange} />);
  const chip = screen.getByRole('button', { name: 'Back', pressed: false });
  expect(chip).toHaveAttribute('type', 'button');
  expect(chip).toHaveClass('sb-state-layer');
  expect(chip).not.toHaveAttribute('data-pressed');
  await userEvent.click(chip);
  expect(chip).toHaveAttribute('aria-pressed', 'true');
  expect(chip).toHaveAttribute('data-pressed', 'true');
  await userEvent.keyboard(' ');
  expect(chip).toHaveAttribute('aria-pressed', 'false');
  expect(onChange.mock.calls).toEqual([[true], [false]]);
});

test('a disabled chip does not toggle; className and ref reach the button', async () => {
  const onPressedChange = vi.fn();
  const ref = createRef<HTMLButtonElement>();
  render(<SbChip label="Back" pressed disabled onPressedChange={onPressedChange} className="own" ref={ref} />);
  expect(ref.current).toBeDisabled();
  expect(ref.current).toHaveAttribute('data-disabled', 'true');
  expect(ref.current).toHaveClass('own');
  await userEvent.click(screen.getByRole('button'));
  expect(onPressedChange).not.toHaveBeenCalled();
});

test('a start goes before the label and is not read out', () => {
  render(<SbChip label="Back" pressed={false} onPressedChange={() => {}} start={<span role="img" aria-label="Figure" />} />);
  const chip = screen.getByRole('button', { name: 'Back' });
  expect(chip).toHaveAttribute('data-start', 'true');
  expect(chip.firstElementChild).toHaveAttribute('aria-hidden', 'true');
  expect(chip.firstElementChild).toHaveAttribute('data-part', 'start');
});
