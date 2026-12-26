import { act, fireEvent, render, screen, within } from '@testing-library/react';
import { setPrefersMotion, setTestWidth } from '../../../../test/setup';
import { CHART_ENTER_MS } from '../../foundation/motion';
import { SbBars, type SbBarItem } from './SbBars';

const bars: SbBarItem[] = [
  { key: 'W49', main: 6, helping: 3 },
  { key: 'W50', main: 0 },
  { key: 'W51', main: 12, current: true },
];

const label = 'Chest: sets per week';
const rect = (key: string, part: string) => document.querySelector(`[data-key="${key}"] [data-part="${part}"]`);
const num = (el: Element | null, name: string) => Number(el!.getAttribute(name));

test('helping is stacked on main, heights share one scale', () => {
  render(<SbBars label={label} bars={bars} max={12} colorGroup="chest" />);
  expect(num(rect('W51', 'main'), 'height')).toBe(32);
  expect(num(rect('W49', 'main'), 'height')).toBe(16);
  expect(num(rect('W49', 'helping'), 'height')).toBe(8);
  expect(num(rect('W49', 'helping'), 'y') + 8).toBe(num(rect('W49', 'main'), 'y'));
  expect(rect('W50', 'main')).toBeNull();
  expect(num(rect('W51', 'main'), 'width')).toBe(6);
  expect(rect('W51', 'band')).not.toBeNull();
  expect(rect('W49', 'band')).toBeNull();
  const root = document.querySelector<HTMLElement>('[data-component="SbBars"]')!;
  expect(root.style.getPropertyValue('--sb-chart-series')).toBe('var(--sb-color-group-chest)');
});

test('without a group the bars are neutral and 12 px', () => {
  render(<SbBars label={label} bars={bars} max={12} />);
  expect(num(rect('W51', 'main'), 'width')).toBe(12);
});

test('the average is a line, and said in words', () => {
  render(<SbBars label={label} bars={bars} max={12} average={6} />);
  expect(document.querySelector('[data-part="average"]')).toHaveAttribute('y1', '16');
  expect(screen.getByRole('group', { name: label })).toHaveAccessibleDescription('Average 6');
});

test('hover and focus give the tooltip; arrows move from one tab stop', () => {
  render(<SbBars label={label} bars={bars} max={12} />);
  const marks = screen.getAllByRole('img');
  expect(marks.map((m) => m.getAttribute('tabindex'))).toEqual(['-1', '-1', '0']);
  expect(marks[0]).toHaveAccessibleName('W49: 6, helping 3');
  fireEvent.pointerEnter(marks[0]!);
  expect(screen.getByRole('tooltip')).toHaveTextContent('helping 3');
  fireEvent.pointerLeave(marks[0]!);
  fireEvent.focus(marks[2]!);
  fireEvent.keyDown(marks[2]!, { key: 'ArrowLeft' });
  expect(marks[1]).toHaveFocus();
  expect(screen.getByRole('tooltip')).toHaveTextContent('W50');
});

test('the table alternative has a row per bar, dates read as dates', () => {
  render(<SbBars label={label} bars={[{ key: '2026-12-14', main: 9, current: true }]} max={12} />);
  const rows = within(screen.getByRole('table', { name: label })).getAllByRole('row');
  expect(rows).toHaveLength(2);
  expect(rows[1]).toHaveTextContent('14 Dec 2026');
  expect(rows[1]).toHaveTextContent('highlighted');
});

test('520 weeks draw one bar each, inside the width', () => {
  setTestWidth(600);
  const many = Array.from({ length: 520 }, (_, i) => ({ key: `w${i}`, main: 3 }));
  render(<SbBars label={label} bars={many} max={12} colorGroup="back" />);
  const rects = [...document.querySelectorAll('[data-part="main"]')];
  expect(rects).toHaveLength(520);
  expect(num(rects[519]!, 'x') + num(rects[519]!, 'width')).toBeLessThanOrEqual(600);
  expect(num(rects[0]!, 'width')).toBeGreaterThanOrEqual(1);
});

test('no bars says so', () => {
  render(<SbBars label={label} bars={[]} max={0} />);
  expect(screen.getByText('No data in this range')).toBeInTheDocument();
});

test('a bar says the label the page gives it', () => {
  render(<SbBars label={label} bars={[{ key: '2026-12-14', label: 'W51', main: 9 }]} max={12} />);
  expect(screen.getByRole('img')).toHaveAccessibleName('W51: 9');
  expect(within(screen.getByRole('table')).getByRole('rowheader')).toHaveTextContent('W51');
});

test('with motion the bars grow in one wave once', () => {
  vi.useFakeTimers();
  setPrefersMotion(true);
  render(<SbBars label={label} bars={bars} max={12} />);
  const root = document.querySelector('[data-component="SbBars"]')!;
  expect(root).toHaveAttribute('data-entering');
  const wave = () => bars.map((bar) => document.querySelector<SVGElement>(`g[data-key="${bar.key}"]`)!.style.getPropertyValue('--sb-chart-wave'));
  expect(wave()).toEqual(['0', '1', '2']);
  act(() => vi.advanceTimersByTime(CHART_ENTER_MS));
  expect(root).not.toHaveAttribute('data-entering');
  expect(wave()).toEqual(['', '', '']);
  vi.useRealTimers();
});
