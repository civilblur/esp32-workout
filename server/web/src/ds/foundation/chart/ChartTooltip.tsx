import './chart.css';

export interface ChartTooltipProps {
  /** Where the mark is, px from the chart's start. */
  x: number;
  /** The box's top, px: under the mark, as WebStats. @default 0 */
  y?: number;
  /** The chart's width: past its middle the box opens toward the start. */
  chartWidth: number;
  title: string;
  value: string;
  /** Further lines, dim. @default [] */
  notes?: string[];
}

/** The box beside the looked-at mark (WebStats). The pointer passes through it. */
export function ChartTooltip({ x, y = 0, chartWidth, title, value, notes = [] }: ChartTooltipProps) {
  const before = x > chartWidth / 2;
  return (
    <div
      role="tooltip"
      className="sb-chart-tooltip flex flex-col gap-sb-2xs px-sb-sm py-sb-xs"
      data-placement={before ? 'start' : 'end'}
      // The mark's place is data, not a token.
      style={{ top: y, ...(before ? { insetInlineEnd: chartWidth - x } : { insetInlineStart: x }) }}
    >
      <span className="text-sb-label-xs text-sb-description">{title}</span>
      <span className="text-sb-title-lg">{value}</span>
      {notes.map((note) => (
        <span key={note} className="text-sb-body-md text-sb-description">
          {note}
        </span>
      ))}
    </div>
  );
}
