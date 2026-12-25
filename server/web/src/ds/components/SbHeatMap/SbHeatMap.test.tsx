import { act, fireEvent, render, screen, within } from '@testing-library/react';
import { setPrefersMotion, setTestWidth } from '../../../../test/setup';
import { CHART_ENTER_MS } from '../../foundation/motion';
import { heatMapWidth, SbHeatMap, type SbHeatWeek } from './SbHeatMap';

const none = [false, false, false, false, false, false, false];
const on = (...days: number[]) => none.map((_, i) => days.includes(i));

const weeks: SbHeatWeek[] = [
  { start: '2026-09-28', days: on(0, 3), fulfilled: true },
  { start: '2026-10-05', days: none, fulfilled: false },
  { start: '2026-10-12', days: on(1), fulfilled: false, current: true, futureFrom: 3 },
];

const label = 'Training days by month, Monday first';
const cells = (week: string) => [...document.querySelectorAll(`[data-week="${week}"] rect[data-state]`)];
const states = (week: string) => cells(week).map((c) => c.getAttribute('data-state'));

/** `count` Mondays up to 21 Dec 2026. */
const mondays = (count: number): SbHeatWeek[] =>
  Array.from({ length: count }, (_, i) => ({
    start: new Date(Date.UTC(2026, 11, 21) - (count - 1 - i) * 7 * 864e5).toISOString().slice(0, 10),
    days: on(0, 3),
    fulfilled: true,
  }));

test('heat map marks this week in the accent and leaves future days blank', () => {
  render(<SbHeatMap label={label} weeks={weeks} />);
  expect(states('2026-09-28')).toEqual(['done', 'empty', 'empty', 'done', 'empty', 'empty', 'empty']);
  expect(states('2026-10-12')).toEqual(['empty', 'current', 'empty']);
});

test('12 px squares, 4 px gaps, 24 px between months', () => {
  render(<SbHeatMap label={label} weeks={weeks} />);
  const [a, b] = cells('2026-09-28');
  expect(a).toHaveAttribute('width', '12');
  expect(a).toHaveAttribute('height', '12');
  expect(Number(b!.getAttribute('y')) - Number(a!.getAttribute('y'))).toBe(16);
  const x = (week: string) => Number(cells(week)[0]!.getAttribute('x'));
  expect(x('2026-10-12') - x('2026-10-05')).toBe(16);
  // a month of one week is as wide as its name, then the 24 px
  expect(x('2026-10-05') - x('2026-09-28')).toBe(32 + 24);
  const texts = [...document.querySelectorAll('svg text')].map((t) => t.textContent);
  expect(texts).toEqual(['M', 'W', 'F', 'SEP', 'OCT']);
});

test('shows the newest weeks that fit, at the same square size', () => {
  setTestWidth(200);
  render(<SbHeatMap label={label} weeks={mondays(20)} />);
  const shown = [...document.querySelectorAll('[data-week]')];
  expect(shown.length).toBeGreaterThan(4);
  expect(shown.length).toBeLessThan(12);
  expect(shown.at(-1)).toHaveAttribute('data-week', '2026-12-21');
  for (const rect of document.querySelectorAll('rect[data-state]')) {
    expect(rect).toHaveAttribute('width', '12');
    expect(Number(rect.getAttribute('x')) + 12).toBeLessThanOrEqual(200);
  }
});

test('520 weeks draw only the visible squares; the table keeps them all', () => {
  render(<SbHeatMap label={label} weeks={mondays(520)} />);
  expect(document.querySelectorAll('[data-week]').length).toBeLessThan(80);
  const table = screen.getByRole('table', { name: label });
  expect(within(table).getAllByRole('row')).toHaveLength(521);
});

test('one tab stop on the newest week; hover, focus and arrows give the tooltip', () => {
  render(<SbHeatMap label={label} weeks={weeks} />);
  const marks = screen.getAllByRole('img');
  expect(marks.map((m) => m.getAttribute('tabindex'))).toEqual(['-1', '-1', '0']);
  expect(marks[0]).toHaveAccessibleName('Week of 28 Sep 2026: Mon, Thu, target met');
  fireEvent.pointerEnter(marks[0]!);
  expect(screen.getByRole('tooltip')).toHaveTextContent('Mon, Thu');
  fireEvent.pointerLeave(marks[0]!);
  expect(screen.queryByRole('tooltip')).toBeNull();
  fireEvent.focus(marks[2]!);
  expect(screen.getByRole('tooltip')).toHaveTextContent('this week');
  fireEvent.keyDown(marks[2]!, { key: 'ArrowLeft' });
  expect(marks[1]).toHaveFocus();
  expect(screen.getByRole('tooltip')).toHaveTextContent('none');
  fireEvent.blur(marks[1]!);
  expect(screen.queryByRole('tooltip')).toBeNull();
});

test('no weeks says so', () => {
  render(<SbHeatMap label={label} weeks={[]} />);
  expect(screen.getByText('No data in this range')).toBeInTheDocument();
});

test('says how many weeks it shows, again as the width changes', () => {
  const shown = vi.fn();
  render(<SbHeatMap label={label} weeks={mondays(60)} onShownWeeksChange={shown} />);
  const count = () => document.querySelectorAll('[data-week]').length;
  expect(shown).toHaveBeenLastCalledWith(count());
  setTestWidth(200);
  expect(shown).toHaveBeenLastCalledWith(count());
  expect(count()).toBeLessThan(12);
});

test('heatMapWidth is the narrowest map that shows every week', () => {
  const shownAt = (width: number) => {
    setTestWidth(width);
    const { unmount } = render(<SbHeatMap label={label} weeks={mondays(13)} />);
    const count = document.querySelectorAll('[data-week]').length;
    unmount();
    return count;
  };
  const width = heatMapWidth(mondays(13));
  expect(shownAt(width)).toBe(13);
  expect(shownAt(width - 1)).toBe(12);
});

test('with motion the squares fill in one wave once: oldest week first, top to bottom', () => {
  vi.useFakeTimers();
  setPrefersMotion(true);
  render(<SbHeatMap label={label} weeks={weeks} />);
  const root = document.querySelector('[data-component="SbHeatMap"]')!;
  expect(root).toHaveAttribute('data-entering');
  const wave = (week: string) => cells(week).map((c) => (c as SVGElement).style.getPropertyValue('--sb-chart-wave'));
  expect(wave('2026-09-28')).toEqual(['0', '1', '2', '3', '4', '5', '6']);
  expect(wave('2026-10-12')).toEqual(['2', '3', '4']);
  act(() => vi.advanceTimersByTime(CHART_ENTER_MS));
  expect(root).not.toHaveAttribute('data-entering');
  expect(wave('2026-09-28')).toEqual(['', '', '', '', '', '', '']);
  vi.useRealTimers();
});

test('without motion nothing enters', () => {
  render(<SbHeatMap label={label} weeks={weeks} />);
  expect(document.querySelector('[data-component="SbHeatMap"]')).not.toHaveAttribute('data-entering');
});
