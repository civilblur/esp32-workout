import { fireEvent, render, screen, within } from '@testing-library/react';
import { setTestWidth } from '../../../../test/setup';
import { SbPointChart, type SbChartPoint } from './SbPointChart';

const points: SbChartPoint[] = [
  { key: 'a', day: '2026-10-05', value: 52.5, valueLabel: '×8' },
  { key: 'b', day: '2026-10-12', value: 55, valueLabel: '×6', marked: true },
  { key: 'c', day: '2026-10-26', value: 60, valueLabel: '×8', current: true },
];

const props = {
  label: 'Deadlifts, top set per session',
  points,
  first: '2026-10-05',
  last: '2026-10-26',
  unit: 'KG',
  size: 'lg',
} as const;

const mark = (name: RegExp) => screen.getByRole('button', { name });
const circles = () => document.querySelectorAll('circle[data-key]');

test('point chart calls onPointSelect with the point key', () => {
  const select = vi.fn();
  render(<SbPointChart {...props} onPointSelect={select} />);
  fireEvent.click(mark(/^12 Oct 2026/));
  expect(select).toHaveBeenLastCalledWith('b');
  fireEvent.keyDown(mark(/^26 Oct 2026/), { key: 'Enter' });
  expect(select).toHaveBeenLastCalledWith('c');
  fireEvent.keyDown(mark(/^26 Oct 2026/), { key: ' ' });
  expect(select).toHaveBeenLastCalledWith('c');
});

test('selecting the selected point again clears it, and Escape does too', () => {
  const select = vi.fn();
  render(<SbPointChart {...props} selectedKey="b" onPointSelect={select} />);
  expect(mark(/^12 Oct/)).toHaveAttribute('aria-pressed', 'true');
  expect(screen.getByRole('tooltip')).toHaveTextContent('55 KG');
  fireEvent.click(mark(/^12 Oct/));
  expect(select).toHaveBeenLastCalledWith(null);
  fireEvent.keyDown(mark(/^12 Oct/), { key: 'Escape' });
  expect(select).toHaveBeenLastCalledWith(null);
});

test('one tab stop, arrows move between points, focus shows the tooltip', () => {
  render(<SbPointChart {...props} />);
  const marks = screen.getAllByRole('img');
  expect(marks.map((m) => m.getAttribute('tabindex'))).toEqual(['-1', '-1', '0']);
  expect(screen.queryByRole('tooltip')).toBeNull();
  fireEvent.focus(marks[2]!);
  expect(screen.getByRole('tooltip')).toHaveTextContent('26 Oct 2026');
  fireEvent.keyDown(marks[2]!, { key: 'ArrowLeft' });
  expect(marks[1]).toHaveFocus();
  expect(screen.getByRole('tooltip')).toHaveTextContent('55 KG');
  fireEvent.keyDown(marks[1]!, { key: 'Home' });
  expect(marks[0]).toHaveFocus();
  fireEvent.keyDown(marks[0]!, { key: 'Escape' });
  expect(screen.queryByRole('tooltip')).toBeNull();
});

test('hovering the plot picks the nearest point by x', () => {
  setTestWidth(250);
  render(<SbPointChart {...props} />);
  fireEvent.pointerMove(document.querySelector('svg')!, { clientX: 40 });
  expect(screen.getByRole('tooltip')).toHaveTextContent('5 Oct 2026');
  fireEvent.pointerMove(document.querySelector('svg')!, { clientX: 240 });
  expect(screen.getByRole('tooltip')).toHaveTextContent('26 Oct 2026');
  fireEvent.pointerLeave(document.querySelector('svg')!);
  expect(screen.queryByRole('tooltip')).toBeNull();
});

test('points sit by date, marked and current ones are told apart', () => {
  render(<SbPointChart {...props} />);
  const [a, b, c] = [...circles()];
  const x = (el: Element) => Number(el.getAttribute('cx'));
  expect((x(b!) - x(a!)) / (x(c!) - x(a!))).toBeCloseTo(1 / 3);
  expect(b).toHaveAttribute('data-marked');
  expect(c).toHaveAttribute('data-current');
  expect(a).not.toHaveAttribute('data-marked');
});

test('the text alternative names every point; colour is never the only mark', () => {
  render(<SbPointChart {...props} yFormat={(v) => v.toFixed(1)} />);
  const table = screen.getByRole('table', { name: props.label });
  const rows = within(table).getAllByRole('row');
  expect(rows).toHaveLength(4);
  expect(rows[2]).toHaveTextContent('12 Oct 2026');
  expect(rows[2]).toHaveTextContent('55.0 KG');
  expect(rows[2]).toHaveTextContent('new best');
  expect(rows[3]).toHaveTextContent('this week');
  expect(screen.getByRole('group', { name: props.label })).toBeInTheDocument();
});

test('lg draws value labels, y ticks and the area; sm does not', () => {
  const { unmount } = render(<SbPointChart {...props} />);
  const texts = () => [...document.querySelectorAll('svg text')].map((t) => t.textContent);
  expect(texts()).toEqual(expect.arrayContaining(['KG', '×6', '55', '60']));
  expect(document.querySelector('[data-part="area"]')).not.toBeNull();
  unmount();
  render(<SbPointChart {...props} size="sm" />);
  expect(texts()).not.toContain('×6');
  expect(texts()).not.toContain('KG');
  expect(document.querySelector('[data-part="area"]')).toBeNull();
});

test('121 monthly points draw one mark each, and labels and ticks thin out', () => {
  const monthly = Array.from({ length: 121 }, (_, i) => {
    const day = new Date(Date.UTC(2016, 11 + i, 1)).toISOString().slice(0, 10);
    return { key: day, day, value: 40 + i / 4, valueLabel: '×8' };
  });
  setTestWidth(1000);
  render(<SbPointChart {...props} points={monthly} first={monthly[0]!.day} last={monthly[120]!.day} />);
  expect(circles()).toHaveLength(121);
  const texts = [...document.querySelectorAll('svg text')].map((t) => t.textContent);
  expect(texts.filter((t) => t === '×8').length).toBeLessThan(40);
  expect(texts).toContain('2020');
  expect(texts).not.toContain('MAR');
  expect(document.querySelectorAll('[tabindex="0"]')).toHaveLength(1);
});

test('no points says so', () => {
  render(<SbPointChart {...props} points={[]} />);
  expect(screen.getByText('No data in this range')).toBeInTheDocument();
  expect(document.querySelector('svg')).toBeNull();
});

test('root takes className and attributes', () => {
  render(<SbPointChart {...props} className="x" id="chart" />);
  const root = document.querySelector('[data-component="SbPointChart"]')!;
  expect(root).toHaveClass('x');
  expect(root).toHaveAttribute('id', 'chart');
  expect(root).toHaveAttribute('data-size', 'lg');
});

test('data that arrives after an empty first render is measured and drawn', () => {
  const { rerender } = render(<SbPointChart {...props} points={[]} />);
  rerender(<SbPointChart {...props} />);
  expect(circles()).toHaveLength(3);
});
