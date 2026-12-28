// The design system's own words. Text an app supplies arrives as props. A message with values is a function of them.
export interface SbMessages {
  layer: { close: string };
  /** The menu rail's button, and the menu layer it opens (its title). */
  shell: { openMenu: string; menu: string };
  confirm: { cancel: string };
  /** A select's search field (its placeholder and name), and what its list says in place of the rows. */
  select: { search: string; noMatch: string; loading: string };
  table: { showMore: (n: number) => string };
  chart: {
    noData: string;
    /** Month names, January first; axes show them in capitals. */
    months: readonly string[];
    /** Weekday names, Monday first; their first letters label the heat map's rows. */
    weekdays: readonly string[];
    date: string;
    value: string;
    note: string;
    week: string;
    trainingDays: string;
    target: string;
    targetMet: string;
    targetMissed: string;
    none: string;
    period: string;
    helping: string;
    newBest: string;
    thisWeek: string;
    highlighted: string;
    weekOf: (day: string) => string;
    helpingValue: (value: string) => string;
    average: (value: string) => string;
  };
}

export const sbMessagesEn: SbMessages = {
  layer: { close: 'Close' },
  shell: { openMenu: 'Open menu', menu: 'MENU' },
  confirm: { cancel: 'CANCEL' },
  select: { search: 'Search', noMatch: 'Nothing matches', loading: 'Loading…' },
  table: { showMore: (n) => `SHOW ${n} MORE` },
  chart: {
    noData: 'No data in this range',
    months: ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'],
    weekdays: ['Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat', 'Sun'],
    date: 'Date',
    value: 'Value',
    note: 'Note',
    week: 'Week',
    trainingDays: 'Training days',
    target: 'Target',
    targetMet: 'target met',
    targetMissed: 'target not met',
    none: 'none',
    period: 'Period',
    helping: 'Helping',
    newBest: 'new best',
    thisWeek: 'this week',
    highlighted: 'highlighted',
    weekOf: (day) => `Week of ${day}`,
    helpingValue: (value) => `helping ${value}`,
    average: (value) => `Average ${value}`,
  },
};
