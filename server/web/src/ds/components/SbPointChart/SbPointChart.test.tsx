import { act, fireEvent, render, screen, within } from '@testing-library/react';
import { setPrefersMotion, setTestWidth } from '../../../../test/setup';
import { CHART_ENTER_MS } from '../../foundation/motion';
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
  select.mockClear();
  fireEvent.keyDown(mark(/^26 Oct 2026/), { key: 'Enter' });
  expect(select).toHaveBeenCalledExactlyOnceWith('c');
  select.mockClear();
  fireEvent.keyDown(mark(/^26 Oct 2026/), { key: ' ' });
  expect(select).toHaveBeenCalledExactlyOnceWith('c');
});

test('selecting the selected point again clears it, and Escape does too', () => {
  const select = vi.fn();
  render(<SbPointChart {...props} selectedKey="b" onPointSelect={select} />);
  expect(mark(/^12 Oct/)).toHaveAttribute('aria-pressed', 'true');
  expect(screen.getByRole('tooltip')).toHaveTextContent('55 KG');
  fireEvent.click(mark(/^12 Oct/));
  expect(select).toHaveBeenLastCalledWith(null);
  select.mockClear();
  fireEvent.keyDown(mark(/^12 Oct/), { key: 'Escape' });
  expect(select).toHaveBeenCalledExactlyOnceWith(null);
});

test('one tab stop, arrows move between points, focus shows the tooltip', () => {
  render(<SbPointChart {...props} />);
  const marks = screen.getAllByRole('img');
  expect(marks.map((m) => m.getAttribute('tabindex'))).toEqual(['-1', '-1', '0']);
  expect(screen.queryByRole('tooltip')).toBeNull();
  fireEvent.focus(marks[2]!);
  expect(screen.getByRole('tooltip')).toHaveTextContent('Mon 26 Oct');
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
  expect(screen.getByRole('tooltip')).toHaveTextContent('Mon 5 Oct');
  fireEvent.pointerMove(document.querySelector('svg')!, { clientX: 240 });
  expect(screen.getByRole('tooltip')).toHaveTextContent('Mon 26 Oct');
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

test('lg draws value labels and y ticks, sm does not; both draw the area', () => {
  const { unmount } = render(<SbPointChart {...props} />);
  const texts = () => [...document.querySelectorAll('svg text')].map((t) => t.textContent);
  expect(texts()).toEqual(expect.arrayContaining(['KG', '×6', '55', '60']));
  expect(document.querySelector('[data-part="area"]')).not.toBeNull();
  unmount();
  render(<SbPointChart {...props} size="sm" />);
  expect(texts()).not.toContain('×6');
  expect(texts()).not.toContain('KG');
  expect(document.querySelector('[data-part="area"]')).not.toBeNull();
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

test('a month name that would run past the right edge is left out, its grid line kept', () => {
  setTestWidth(320);
  render(<SbPointChart {...props} size="sm" first="2026-09-12" last="2026-12-03" />);
  const texts = [...document.querySelectorAll('svg text')].map((t) => t.textContent);
  expect(texts).toEqual(expect.arrayContaining(['OCT', 'NOV']));
  // 1 Dec stands 2 days from the end: "DEC" would be cut.
  expect(texts).not.toContain('DEC');
  expect(document.querySelectorAll('[data-part="grid"]')).toHaveLength(3);
});

test('the only year label is never left out: it ends at the right edge (390 px: "2027", not "202")', () => {
  setTestWidth(320);
  render(<SbPointChart {...props} size="sm" first="2026-10-12" last="2027-01-03" />);
  const year = [...document.querySelectorAll('svg text')].find((t) => t.textContent === '2027')!;
  expect(year).toBeDefined();
  // Four characters of 8 px end at the chart's 320 px.
  expect(Number(year.getAttribute('x'))).toBe(320 - 4 * 8);
  expect(document.querySelectorAll('[data-part="grid"]')).toHaveLength(3);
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

test('not interactive: a picture with a name, nothing to focus, safe inside a card button', () => {
  const open = vi.fn();
  render(
    <button type="button" onClick={open}>
      <SbPointChart {...props} size="sm" interactive={false} />
    </button>,
  );
  const svg = document.querySelector('svg')!;
  expect(screen.getByRole('button', { name: props.label })).toBeInTheDocument();
  expect(svg).toHaveAttribute('role', 'img');
  expect(svg).toHaveAccessibleName(props.label);
  expect(circles()).toHaveLength(3);
  expect(screen.getByRole('button').querySelector('[tabindex], table, div, p')).toBeNull();
  expect(screen.getAllByRole('button')).toHaveLength(1);
  fireEvent.pointerMove(svg, { clientX: 40 });
  expect(screen.queryByRole('tooltip')).toBeNull();
  fireEvent.click(circles()[1]!);
  expect(open).toHaveBeenCalledOnce();
});

test('without onPointSelect a click on a point or the plot reaches what is around', () => {
  const open = vi.fn();
  render(
    <div onClick={open}>
      <SbPointChart {...props} />
    </div>,
  );
  fireEvent.click(circles()[1]!);
  fireEvent.click(document.querySelector('svg')!);
  expect(open).toHaveBeenCalledTimes(2);
});

test('a point says its detail in the tooltip, its name and the table', () => {
  const detailed = points.map((p) => (p.key === 'b' ? { ...p, detail: 'Routine B, variant B2' } : p));
  render(<SbPointChart {...props} points={detailed} />);
  const point = screen.getByRole('img', { name: /^12 Oct 2026.*Routine B, variant B2/ });
  fireEvent.focus(point);
  expect(screen.getByRole('tooltip')).toHaveTextContent('Mon 12 Oct');
  expect(screen.getByRole('tooltip')).toHaveTextContent('Routine B, variant B2');
  expect(within(screen.getByRole('table')).getAllByRole('row')[2]).toHaveTextContent('Routine B, variant B2');
});

test('the tooltip says the year once the range crosses years', () => {
  render(<SbPointChart {...props} first="2025-12-01" />);
  fireEvent.focus(screen.getAllByRole('img')[0]!);
  expect(screen.getByRole('tooltip')).toHaveTextContent('Mon 5 Oct 2026');
});

test('tooltipHidden leaves the detail to the page, selection and hover included', () => {
  render(<SbPointChart {...props} selectedKey="b" onPointSelect={() => {}} tooltipHidden />);
  expect(screen.queryByRole('tooltip')).toBeNull();
  fireEvent.focus(mark(/^26 Oct/));
  fireEvent.pointerMove(document.querySelector('svg')!, { clientX: 40 });
  expect(screen.queryByRole('tooltip')).toBeNull();
  expect(document.querySelector('[data-part="cursor"]')).not.toBeNull();
});

test('after Escape, picking the point again brings the tooltip back', () => {
  render(<SbPointChart {...props} onPointSelect={() => {}} />);
  const point = mark(/^26 Oct/);
  fireEvent.focus(point);
  fireEvent.keyDown(point, { key: 'Escape' });
  expect(screen.queryByRole('tooltip')).toBeNull();
  fireEvent.keyDown(point, { key: 'Enter' });
  expect(screen.getByRole('tooltip')).toBeInTheDocument();
});

test('long values get room left of the plot', () => {
  const volume = points.map((p) => ({ ...p, value: p.value * 200 }));
  render(<SbPointChart {...props} points={volume} unit="KG" />);
  const baseline = document.querySelector('[data-part="baseline"]')!;
  expect(Number(baseline.getAttribute('x1'))).toBeGreaterThan(40);
});

test('valueText and dayText are read in place of the value, its label and the date', () => {
  const [first, ...others] = points;
  const own = { ...first!, valueText: '52.5 KG × 8', dayText: 'OCT 2026', detail: 'Routine A' };
  render(<SbPointChart {...props} points={[own, ...others]} />);
  const point = screen.getByRole('img', { name: 'OCT 2026, 52.5 KG × 8, Routine A' });
  fireEvent.focus(point);
  const tooltip = screen.getByRole('tooltip');
  expect(within(tooltip).getByText('52.5 KG × 8')).toBeInTheDocument();
  expect(within(tooltip).getByText('OCT 2026')).toBeInTheDocument();
  expect(within(tooltip).queryByText('×8')).toBeNull();
  const row = within(screen.getByRole('table')).getAllByRole('row')[1]!;
  expect(row).toHaveTextContent('OCT 202652.5 KG × 8Routine A');
  // The label over the point stays.
  expect(document.querySelector('svg')).toHaveTextContent('×8');
});

test('with motion the line and its area are uncovered once, each point as the line reaches it', () => {
  vi.useFakeTimers();
  setPrefersMotion(true);
  render(<SbPointChart {...props} />);
  const root = document.querySelector('[data-component="SbPointChart"]')!;
  expect(root).toHaveAttribute('data-entering');
  const along = [...circles()].map((c) => Number((c as SVGElement).style.getPropertyValue('--sb-chart-along')));
  expect(along[0]).toBe(0);
  expect(along[2]).toBe(1);
  expect(along[1]).toBeCloseTo(1 / 3);
  act(() => vi.advanceTimersByTime(CHART_ENTER_MS));
  expect(root).not.toHaveAttribute('data-entering');
  expect((circles()[0] as SVGElement).style.getPropertyValue('--sb-chart-along')).toBe('');
  vi.useRealTimers();
});
