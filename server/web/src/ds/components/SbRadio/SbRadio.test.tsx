import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef, useState } from 'react';
import { SbRadio } from './SbRadio';

function Group({ onChange }: { onChange: (value: string, checked: boolean) => void }) {
  const [value, setValue] = useState('a');
  return ['a', 'b'].map((option) => (
    <SbRadio
      key={option}
      name="handle"
      value={option}
      label={`Handle ${option}`}
      checked={value === option}
      onCheckedChange={(checked) => {
        onChange(option, checked);
        setValue(option);
      }}
    />
  ));
}

test('SbRadio reports checked', async () => {
  const onChange = vi.fn();
  render(<Group onChange={onChange} />);
  const [first, second] = [screen.getByRole('radio', { name: 'Handle a' }), screen.getByRole('radio', { name: 'Handle b' })];
  expect(first).toBeChecked();
  await userEvent.click(second);
  expect(second).toBeChecked();
  expect(first).not.toBeChecked();
  expect(onChange.mock.calls).toEqual([['b', true]]);
  // The native group: arrows move and check.
  await userEvent.keyboard('{ArrowLeft}');
  expect(first).toBeChecked();
  expect(onChange).toHaveBeenLastCalledWith('a', true);
});

test('a disabled radio does not; the root takes className, the input ref', async () => {
  const onCheckedChange = vi.fn();
  const ref = createRef<HTMLInputElement>();
  const { container } = render(
    <SbRadio name="n" value="v" label="L" checked={false} disabled onCheckedChange={onCheckedChange} className="own" ref={ref} />,
  );
  const root = container.firstElementChild;
  expect(root).toHaveAttribute('data-component', 'SbRadio');
  expect(root).toHaveAttribute('data-disabled', 'true');
  expect(root).toHaveClass('sb-state-layer', 'own');
  expect(ref.current).toBeDisabled();
  expect(ref.current).toHaveAttribute('value', 'v');
  await userEvent.click(screen.getByRole('radio'));
  expect(onCheckedChange).not.toHaveBeenCalled();
});
