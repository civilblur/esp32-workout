// The design system's own words. Text an app supplies arrives as props. A message with values is a function of them.
export interface SbMessages {
  layer: { close: string };
  confirm: { cancel: string };
  table: { showMore: (n: number) => string };
  chart: { noData: string };
}

export const sbMessagesEn: SbMessages = {
  layer: { close: 'Close' },
  confirm: { cancel: 'CANCEL' },
  table: { showMore: (n) => `SHOW ${n} MORE` },
  chart: { noData: 'No data in this range' },
};
