/** A chart value: at most two decimals. */
export const formatValue = (value: number): string => String(Math.round(value * 100) / 100);
