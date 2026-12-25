import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { createRef, useState } from 'react';
import { SbField } from './SbField';

function Named({ onValueChange }: { onValueChange: (value: string) => void }) {
  const [value, setValue] = useState('');
  return (
    <SbField label="NAME">
      <SbField.Input
        value={value}
        onValueChange={(next) => {
          onValueChange(next);
          setValue(next);
        }}
      />
    </SbField>
  );
}

test('SbField labels its input', async () => {
  const onValueChange = vi.fn();
  render(<Named onValueChange={onValueChange} />);
  const input = screen.getByLabelText('NAME');
  expect(input).toHaveAttribute('type', 'text');
  expect(input).not.toHaveAttribute('aria-invalid');
  expect(input).not.toHaveAttribute('aria-describedby');
  await userEvent.type(input, 'ab');
  expect(onValueChange).toHaveBeenLastCalledWith('ab');
  expect(input).toHaveValue('ab');
});

test('a hidden label still names the input', () => {
  render(
    <SbField label="Deadlifts sets" labelHidden>
      <SbField.Input value="3" onValueChange={() => {}} type="number" inputMode="numeric" />
    </SbField>,
  );
  expect(screen.getByLabelText('Deadlifts sets')).toHaveValue(3);
  expect(screen.getByText('Deadlifts sets')).toHaveClass('sr-only');
});

test('an error marks the input invalid and describes it', () => {
  render(
    <SbField label="PASSWORD" description="At least 6" error="Wrong password">
      <SbField.Input value="" onValueChange={() => {}} type="password" />
    </SbField>,
  );
  const input = screen.getByLabelText('PASSWORD');
  expect(input).toHaveAttribute('aria-invalid', 'true');
  expect(input).toHaveAccessibleDescription('At least 6 Wrong password');
  expect(screen.getByRole('alert')).toHaveTextContent('Wrong password');
});

test('SbField.Select reports the picked value', async () => {
  const onValueChange = vi.fn();
  render(
    <SbField label="TYPE">
      <SbField.Select
        value="push"
        onValueChange={onValueChange}
        options={[
          { value: 'push', label: 'Push' },
          { value: 'pull', label: 'Pull' },
          { value: 'legs', label: 'Legs', disabled: true },
        ]}
      />
    </SbField>,
  );
  const select = screen.getByRole('combobox', { name: 'TYPE' });
  expect(select).toHaveValue('push');
  expect(screen.getByRole('option', { name: 'Legs' })).toBeDisabled();
  await userEvent.selectOptions(select, 'pull');
  expect(onValueChange).toHaveBeenCalledWith('pull');
});

test('SbField.TextArea reports its text', async () => {
  const onValueChange = vi.fn();
  render(
    <SbField label="NOTE">
      <SbField.TextArea value="" onValueChange={onValueChange} maxLength={160} />
    </SbField>,
  );
  const area = screen.getByLabelText('NOTE');
  expect(area).toHaveAttribute('rows', '3');
  expect(area).toHaveAttribute('maxlength', '160');
  await userEvent.type(area, 'x');
  expect(onValueChange).toHaveBeenCalledWith('x');
});

test('the root takes className and ref; the control its own; two fields have two ids', () => {
  const root = createRef<HTMLDivElement>();
  const input = createRef<HTMLInputElement>();
  const { container } = render(
    <>
      <SbField label="A" className="own" ref={root}>
        <SbField.Input value="" onValueChange={() => {}} className="control" ref={input} name="user" />
      </SbField>
      <SbField label="B">
        <SbField.Input value="" onValueChange={() => {}} />
      </SbField>
    </>,
  );
  expect(root.current).toBe(container.firstElementChild);
  expect(root.current).toHaveClass('own');
  expect(root.current).toHaveAttribute('data-component', 'SbField');
  expect(input.current).toHaveClass('control');
  expect(input.current).toHaveAttribute('name', 'user');
  expect(screen.getByLabelText('A').id).not.toBe(screen.getByLabelText('B').id);
});
