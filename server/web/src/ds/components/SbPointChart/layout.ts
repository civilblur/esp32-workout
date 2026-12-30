// Where things go on a date axis. Pure: days are `YYYY-MM-DD`, counted in UTC so no time zone moves them.
import { sbMessagesEn } from '../../locales/en';

const DAY_MS = 864e5;

const parts = (day: string): [year: number, month: number, date: number] => {
  const [year, month, date] = day.split('-').map(Number);
  return [year!, month!, date!];
};

/** Days since 1970-01-01. */
export function dayNumber(day: string): number {
  const [year, month, date] = parts(day);
  return Date.UTC(year, month - 1, date) / DAY_MS;
}

/** `20 Nov 2026`. */
export function formatDay(day: string, months: readonly string[] = sbMessagesEn.chart.months): string {
  const [year, month, date] = parts(day);
  return `${date} ${months[month - 1]} ${year}`;
}

/** `Fri 20 Nov`, as a tooltip's title; `withYear` where the axis crosses years. */
export function formatWeekday(
  day: string,
  withYear: boolean,
  { weekdays, months }: Pick<typeof sbMessagesEn.chart, 'weekdays' | 'months'> = sbMessagesEn.chart,
): string {
  const [year, month, date] = parts(day);
  // 1970-01-01 was a Thursday; the list starts on Monday.
  const weekday = weekdays[(dayNumber(day) + 3) % 7];
  return `${weekday} ${date} ${months[month - 1]}${withYear ? ` ${year}` : ''}`;
}

/** By date, never evenly spaced; a range of one day sits in the middle. */
export function scaleX(day: string, first: string, last: string, width: number): number {
  const span = dayNumber(last) - dayNumber(first);
  return span === 0 ? width / 2 : ((dayNumber(day) - dayNumber(first)) * width) / span;
}

/** The multiples, inside [min, max], of the smallest step of 1, 2, 2.5 or 5 × 10^n that gives at most `maxCount`. */
export function niceTicks(min: number, max: number, maxCount: number): number[] {
  if (!(max > min) || maxCount < 1) return [min];
  // Two powers of ten under the even split: that step always gives too many.
  for (let power = Math.floor(Math.log10((max - min) / maxCount)) - 2; ; power++) {
    for (const base of [1, 2, 2.5, 5]) {
      const step = base * 10 ** power;
      const from = Math.ceil(min / step - 1e-9);
      const count = Math.floor(max / step + 1e-9) - from + 1;
      if (count <= maxCount) {
        return Array.from({ length: Math.max(count, 0) }, (_, i) => Number(((from + i) * step).toFixed(10)));
      }
    }
  }
}

export interface SbMonthTick {
  day: string;
  label: string;
}

/** A month's name in capitals; the year for a January when the range crosses years (W26). */
const monthLabel = (year: number, month: number, crossesYears: boolean, months: readonly string[]) =>
  month === 1 && crossesYears ? String(year) : months[month - 1]!.toUpperCase();

/** The first of each month from `first` to `last`. */
export function monthTicks(
  first: string,
  last: string,
  months: readonly string[] = sbMessagesEn.chart.months,
): SbMonthTick[] {
  const [firstYear, firstMonth, firstDate] = parts(first);
  const crossesYears = firstYear !== parts(last)[0];
  const ticks: SbMonthTick[] = [];
  for (let at = firstYear * 12 + firstMonth - 1 + (firstDate === 1 ? 0 : 1); ; at++) {
    const year = Math.floor(at / 12);
    const month = (at % 12) + 1;
    const day = `${year}-${String(month).padStart(2, '0')}-01`;
    if (day > last) return ticks;
    ticks.push({ day, label: monthLabel(year, month, crossesYears, months) });
  }
}

/**
 * The Mondays from `first` to `last`, for a range too short for month names (fewer than two month starts), every
 * n-th of them so they stand at least `minGap` px apart on `width` px: `7 DEC` for the first and where the month
 * changes, else the date alone (`14`); the first in a new year its year (`2027`), as `monthTicks` names January.
 */
export function weekTicks(
  first: string,
  last: string,
  width: number,
  minGap: number,
  months: readonly string[] = sbMessagesEn.chart.months,
): SbMonthTick[] {
  const mondays: string[] = [];
  const start = dayNumber(first);
  for (let at = start + ((7 - ((start + 3) % 7)) % 7); at <= dayNumber(last); at += 7) {
    mondays.push(new Date(at * DAY_MS).toISOString().slice(0, 10));
  }
  const every = Math.ceil(mondays.length / Math.max(1, Math.floor(width / minGap)));
  let month = 0;
  let year = parts(first)[0];
  return mondays
    .filter((_, i) => i % every === 0)
    .map((day) => {
      const [y, m, date] = parts(day);
      const label = y !== year ? String(y) : m === month ? String(date) : `${date} ${months[m - 1]!.toUpperCase()}`;
      month = m;
      year = y;
      return { day, label };
    });
}

export interface SbPlacedTick extends SbMonthTick {
  /** The grid line's x, drawn for every tick. */
  x: number;
  /** Where its label starts; null where it is left out (its line stays). */
  textX: number | null;
}

/**
 * Where each tick's label goes on a chart `width` px wide (`charPx` a character, `air` px after the line): after its
 * line where it fits, else left out, its line kept. A year (`2027`) is never the one left out where it is the only
 * one: it then ends at the right edge, and the labels it would touch are left out instead.
 */
export function placeLabels(
  ticks: (SbMonthTick & { x: number })[],
  width: number,
  charPx: number,
  air: number,
): SbPlacedTick[] {
  const span = (label: string) => label.length * charPx;
  const placed = ticks.map((tick) => ({ ...tick, textX: tick.x + air + span(tick.label) <= width ? tick.x + air : null }));
  const isYear = (tick: SbPlacedTick) => /^\d{4}$/.test(tick.label);
  const years = placed.filter(isYear);
  const lost = years.at(-1);
  if (!lost || years.some((tick) => tick.textX !== null)) return placed;
  lost.textX = Math.max(0, width - span(lost.label));
  for (const tick of placed) {
    if (tick !== lost && tick.textX !== null && tick.textX + span(tick.label) + air > lost.textX) tick.textX = null;
  }
  return placed;
}

/** Ticks at least `minGap` px apart on `width` px: every month, else the Januaries, else every n-th of those. */
export function thinTicks(ticks: SbMonthTick[], width: number, minGap: number): SbMonthTick[] {
  const room = Math.max(1, Math.floor(width / minGap));
  if (ticks.length <= room) return ticks;
  const januaries = ticks.filter((tick) => tick.day.slice(5, 7) === '01');
  const from = januaries.length > 1 ? januaries : ticks;
  const every = Math.ceil(from.length / room);
  return from.filter((_, i) => i % every === 0);
}

export interface SbMonthGroup<W> {
  /** 1 to 12. */
  month: number;
  label: string;
  weeks: W[];
}

/** Weeks in order, grouped by the month their Monday falls in. */
export function groupWeeksByMonth<W extends { start: string }>(
  weeks: W[],
  months: readonly string[] = sbMessagesEn.chart.months,
): SbMonthGroup<W>[] {
  const crossesYears = weeks.length > 0 && parts(weeks[0]!.start)[0] !== parts(weeks.at(-1)!.start)[0];
  const groups: SbMonthGroup<W>[] = [];
  let current = '';
  for (const week of weeks) {
    const key = week.start.slice(0, 7);
    if (key === current) {
      groups.at(-1)!.weeks.push(week);
      continue;
    }
    current = key;
    const [year, month] = parts(week.start);
    groups.push({ month, label: monthLabel(year, month, crossesYears, months), weeks: [week] });
  }
  return groups;
}
