import { memo } from 'react';

export interface ChartTableProps {
  /** The chart's label. */
  caption: string;
  headers: string[];
  /** A row per mark; the first cell names it. */
  rows: string[][];
}

/** A chart's text alternative: the same facts, read out only. */
export const ChartTable = memo(function ChartTable({ caption, headers, rows }: ChartTableProps) {
  return (
    <div className="sr-only">
      <table>
        <caption>{caption}</caption>
        <thead>
          <tr>
            {headers.map((header) => (
              <th key={header} scope="col">
                {header}
              </th>
            ))}
          </tr>
        </thead>
        <tbody>
          {rows.map(([name, ...cells], row) => (
            <tr key={row}>
              <th scope="row">{name}</th>
              {cells.map((cell, column) => (
                <td key={column}>{cell}</td>
              ))}
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
});
