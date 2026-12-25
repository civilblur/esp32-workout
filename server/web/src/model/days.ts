/** Days as `YYYY-MM-DD` of the browser's local date (W11). Weeks start on Monday. */
import { copy } from '../app/copy';

const DAY_MS = 86_400_000;

const pad = (n: number, width = 2) => String(n).padStart(width, '0');

// A day is counted as a whole number of UTC days, so no clock change makes one longer or shorter.
const toNumber = (day: string) => Date.parse(`${day}T00:00:00Z`) / DAY_MS;
const fromNumber = (n: number) => new Date(n * DAY_MS).toISOString().slice(0, 10);

/** A real date, written `YYYY-MM-DD`. */
export function isDay(text: string): boolean {
  if (!/^\d{4}-\d{2}-\d{2}$/.test(text)) return false;
  const number = toNumber(text);
  return !Number.isNaN(number) && fromNumber(number) === text;
}

export function localDay(ms: number): string {
  const date = new Date(ms);
  return `${pad(date.getFullYear(), 4)}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`;
}

export function addDays(day: string, n: number): string {
  return fromNumber(toNumber(day) + n);
}

export function daysBetween(from: string, to: string): number {
  return toNumber(to) - toNumber(from);
}

/** Monday 0. 1970-01-01 was a Thursday. */
export function weekday(day: string): number {
  return (((toNumber(day) + 3) % 7) + 7) % 7;
}

export function weekStart(day: string): string {
  return addDays(day, -weekday(day));
}

/** The ISO 8601 week number: a week belongs to the year of its Thursday. */
export function isoWeek(day: string): number {
  const thursday = addDays(weekStart(day), 3);
  return Math.floor(daysBetween(`${thursday.slice(0, 4)}-01-01`, thursday) / 7) + 1;
}

const monthName = (day: string) => copy.months[Number(day.slice(5, 7)) - 1]!;

export function formatDayMonth(day: string): string {
  return `${Number(day.slice(8))} ${monthName(day)}`;
}

export function formatDayShort(day: string): string {
  return `${copy.weekdays[weekday(day)]!} ${formatDayMonth(day)}`.toUpperCase();
}

export function formatTime(ms: number): string {
  const date = new Date(ms);
  return `${pad(date.getHours())}:${pad(date.getMinutes())}`;
}
