/** Days and times as the pages write them, in the copy table's words. */
import { weekday } from '../model/days';
import { copy } from './copy';

const pad = (n: number) => String(n).padStart(2, '0');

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
