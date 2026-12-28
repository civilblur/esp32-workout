import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';
import { useState } from 'react';
import { SbStepper, type SbStepperProps } from './SbStepper';

const words = { label: 'Weekly target', lessLabel: 'Less', moreLabel: 'More' };

function Held({ initial, onValueChange, ...rest }: Partial<SbStepperProps> & { initial: number }) {
  const [value, setValue] = useState(initial);
  return (
    <SbStepper
      {...words}
      min={1}
      max={7}
      {...rest}
      value={value}
      onValueChange={(n) => {
        setValue(n);
        onValueChange?.(n);
      }}
    />
  );
}

test('stepper stops at its bounds', async () => {
  const onValueChange = vi.fn();
  render(<Held initial={1} max={2} onValueChange={onValueChange} />);
  const less = screen.getByRole('button', { name: 'Less' });
  const more = screen.getByRole('button', { name: 'More' });
  expect(less).toHaveAttribute('aria-disabled', 'true');
  await userEvent.click(less);
  expect(onValueChange).not.toHaveBeenCalled();
  await userEvent.click(more);
  expect(onValueChange).toHaveBeenLastCalledWith(2);
  expect(more).toHaveAttribute('aria-disabled', 'true');
  expect(more).toHaveFocus(); // the button pressed to the bound keeps the focus
});

test('stepper formats its value', () => {
  render(
    <SbStepper
      {...words}
      value={90}
      min={0}
      max={600}
      step={15}
      format={(s) => `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`}
      onValueChange={() => {}}
    />,
  );
  const spin = screen.getByRole('spinbutton', { name: 'Weekly target' });
  expect(spin).toHaveTextContent('1:30');
  expect(spin).toHaveAttribute('aria-valuetext', '1:30');
});

test('is a spinbutton with its bounds, its value and its unit', () => {
  render(<SbStepper {...words} value={3} min={2} max={14} unit="days" onValueChange={() => {}} />);
  const spin = screen.getByRole('spinbutton', { name: 'Weekly target' });
  expect(spin).toHaveAttribute('aria-valuenow', '3');
  expect(spin).toHaveAttribute('aria-valuemin', '2');
  expect(spin).toHaveAttribute('aria-valuemax', '14');
  expect(spin).toHaveAttribute('aria-valuetext', '3 days');
  expect(spin).toHaveAttribute('tabindex', '0');
});

test('arrows step, Home and End jump to the bounds, and a step never passes one', async () => {
  const onValueChange = vi.fn();
  render(<Held initial={0.5} min={0.25} max={1} step={0.25} onValueChange={onValueChange} />);
  screen.getByRole('spinbutton').focus();
  await userEvent.keyboard('{ArrowUp}');
  expect(onValueChange).toHaveBeenLastCalledWith(0.75);
  await userEvent.keyboard('{ArrowDown}{ArrowDown}');
  expect(onValueChange).toHaveBeenLastCalledWith(0.25);
  await userEvent.keyboard('{End}');
  expect(onValueChange).toHaveBeenLastCalledWith(1);
  await userEvent.keyboard('{Home}');
  expect(onValueChange).toHaveBeenLastCalledWith(0.25);
  onValueChange.mockClear();
  await userEvent.keyboard('{ArrowDown}');
  expect(onValueChange).not.toHaveBeenCalled();
});

test('a disabled stepper does nothing and leaves the tab order', async () => {
  const onValueChange = vi.fn();
  render(<SbStepper {...words} value={3} min={1} max={7} disabled onValueChange={onValueChange} />);
  const spin = screen.getByRole('spinbutton');
  expect(spin).toHaveAttribute('aria-disabled', 'true');
  expect(spin).toHaveAttribute('tabindex', '-1');
  expect(screen.getByRole('button', { name: 'Less' })).toBeDisabled();
  spin.focus();
  await userEvent.keyboard('{ArrowUp}');
  await userEvent.click(screen.getByRole('button', { name: 'More' }));
  expect(onValueChange).not.toHaveBeenCalled();
});

test("fits the mockups' 136 px columns: 44, a value of at least 46, 44, and the outline", () => {
  const css = readFileSync(join(import.meta.dirname, 'SbStepper.css'), 'utf8');
  const columns = /grid-template-columns: (\d+)px minmax\((\d+)px, 1fr\) (\d+)px;/.exec(css)!.slice(1).map(Number);
  const outline = 2 * Number(/border: (\d+)px solid/.exec(css)![1]);
  expect(columns).toEqual([44, 46, 44]);
  expect(columns.reduce((sum, px) => sum + px, outline)).toBeLessThanOrEqual(136);
  expect(css).not.toContain('flex-wrap'); // a value and its unit stay on one line
});

test('PageUp and PageDown go ten steps, within the bounds', async () => {
  const onValueChange = vi.fn();
  render(<Held initial={90} min={0} max={600} step={15} onValueChange={onValueChange} />);
  screen.getByRole('spinbutton').focus();
  await userEvent.keyboard('{PageUp}');
  expect(onValueChange).toHaveBeenLastCalledWith(240);
  await userEvent.keyboard('{PageDown}{PageDown}');
  expect(onValueChange).toHaveBeenLastCalledWith(0);
});

test('a visible label can name the value', () => {
  render(
    <>
      <span id="rest">REST</span>
      <SbStepper {...words} aria-labelledby="rest" value={90} min={0} max={600} onValueChange={() => {}} />
    </>,
  );
  expect(screen.getByRole('spinbutton', { name: 'REST' })).toBeInTheDocument();
  expect(document.querySelector('[data-component="SbStepper"]')).not.toHaveAttribute('aria-labelledby');
});

// jsdom lays nothing out: this pins the structure and the two rules that place the text.
test('the value is centred with the buttons; the unit is read out, not shown (it is in the label)', () => {
  render(<SbStepper {...words} value={4} min={1} max={7} unit="days" onValueChange={() => {}} />);
  const value = screen.getByRole('spinbutton');
  const text = value.firstElementChild!;
  expect(value.children).toHaveLength(1);
  expect(text).toHaveAttribute('data-part', 'text');
  expect(text).toHaveTextContent(/^4$/);
  expect(value).toHaveAttribute('aria-valuetext', '4 days');
  // One size whatever the number's length.
  expect(text.querySelectorAll('[data-component="SbText"]')).toHaveLength(1);
  const css = readFileSync(join(import.meta.dirname, 'SbStepper.css'), 'utf8');
  const rule = /\[data-part="value"\] \{([^}]*)\}/.exec(css)![1];
  expect(rule).toContain('align-items: center;');
  expect(rule).not.toContain('align-items: baseline;');
});

test('lg is the phone editor size: 56 px wide, 48 px high buttons', () => {
  render(<SbStepper {...words} size="lg" value={4} min={1} max={7} onValueChange={() => {}} />);
  expect(document.querySelector('[data-component="SbStepper"]')).toHaveAttribute('data-size', 'lg');
  const css = readFileSync(join(import.meta.dirname, 'SbStepper.css'), 'utf8');
  const columns = /\[data-size="lg"\] \{([^}]*)\}/.exec(css)![1];
  expect(columns).toContain('grid-template-columns: 56px minmax(46px, 1fr) 56px;');
  const button = /\[data-size="lg"\] > \[data-component="SbIconButton"\] \{([^}]*)\}/.exec(css)![1];
  expect(button).toContain('width: 56px;');
  expect(button).toContain('height: 48px;');
});

test('xl is the readout size: 56 px square buttons and the 40 px value', () => {
  render(<SbStepper {...words} size="xl" value={4} min={1} max={7} unit="KG" onValueChange={() => {}} />);
  expect(document.querySelector('[data-component="SbStepper"]')).toHaveAttribute('data-size', 'xl');
  const value = screen.getByRole('spinbutton').querySelector('[data-component="SbText"]')!;
  expect(value).toHaveClass('text-sb-display-2xl');
  const css = readFileSync(join(import.meta.dirname, 'SbStepper.css'), 'utf8');
  const columns = /\[data-size="xl"\] \{([^}]*)\}/.exec(css)![1];
  expect(columns).toContain('grid-template-columns: 56px minmax(46px, 1fr) 56px;');
  const button = /\[data-size="xl"\] > \[data-component="SbIconButton"\] \{([^}]*)\}/.exec(css)![1];
  expect(button).toContain('width: 56px;');
  expect(button).toContain('height: 56px;');
});

test('stepTo: a press and an arrow go where it says, and a way with nowhere to go is grey', async () => {
  const loads = [1250, 2250, 3250, 6250];
  const stepTo = (value: number, direction: -1 | 1) =>
    direction > 0 ? (loads.find((load) => load > value) ?? null) : (loads.findLast((load) => load < value) ?? null);
  const onValueChange = vi.fn();
  render(<Held initial={3000} min={0} max={500_000} stepTo={stepTo} onValueChange={onValueChange} />);
  const less = screen.getByRole('button', { name: 'Less' });
  const more = screen.getByRole('button', { name: 'More' });
  await userEvent.click(more);
  expect(onValueChange).toHaveBeenLastCalledWith(3250);
  await userEvent.click(more);
  expect(onValueChange).toHaveBeenLastCalledWith(6250);
  expect(more).toHaveAttribute('aria-disabled', 'true');
  await userEvent.click(more);
  expect(onValueChange).toHaveBeenCalledTimes(2);
  screen.getByRole('spinbutton').focus();
  await userEvent.keyboard('{ArrowDown}{ArrowDown}');
  expect(onValueChange).toHaveBeenLastCalledWith(2250);
  // Only the arrows: no jump to a bound the steps never reach.
  await userEvent.keyboard('{End}{PageUp}');
  expect(onValueChange).toHaveBeenLastCalledWith(2250);
  await userEvent.keyboard('{ArrowDown}');
  expect(less).toHaveAttribute('aria-disabled', 'true');
});
