import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef, useState } from 'react';
import { SbCheckbox } from './SbCheckbox';

function Held({ onCheckedChange }: { onCheckedChange: (checked: boolean) => void }) {
  const [checked, setChecked] = useState(false);
  return (
    <SbCheckbox
      label="Auto"
      checked={checked}
      onCheckedChange={(next) => {
        onCheckedChange(next);
        setChecked(next);
      }}
    />
  );
}

test('a checkbox named by its text; a click on the text ticks and clears it', async () => {
  const onCheckedChange = vi.fn();
  render(<Held onCheckedChange={onCheckedChange} />);
  const box = screen.getByRole('checkbox', { name: 'Auto' });
  expect(box).not.toBeChecked();
  await userEvent.click(screen.getByText('Auto'));
  expect(box).toBeChecked();
  await userEvent.click(box);
  expect(box).not.toBeChecked();
  expect(onCheckedChange.mock.calls).toEqual([[true], [false]]);
});

test('disabled, it does nothing; the root takes className, the input ref', async () => {
  const onCheckedChange = vi.fn();
  const ref = createRef<HTMLInputElement>();
  const { container } = render(
    <SbCheckbox label="L" checked disabled onCheckedChange={onCheckedChange} className="own" ref={ref} />,
  );
  expect(container.firstElementChild).toHaveAttribute('data-component', 'SbCheckbox');
  expect(container.firstElementChild).toHaveAttribute('data-disabled', 'true');
  expect(container.firstElementChild).toHaveClass('own');
  // The state layer is told too: a disabled box takes no hover or pressed tint.
  const box = container.querySelector('[data-part="box"]');
  expect(box).toHaveClass('sb-state-layer');
  expect(box).toHaveAttribute('data-disabled', 'true');
  expect(ref.current).toBeDisabled();
  await userEvent.click(screen.getByRole('checkbox'));
  expect(onCheckedChange).not.toHaveBeenCalled();
});
