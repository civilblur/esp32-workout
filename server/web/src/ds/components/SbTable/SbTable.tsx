import type { HTMLAttributes, ReactNode, Ref } from 'react';
import { useSbWidth } from '../../foundation/width';
import { SbBox } from '../SbBox';
import { SbScroll } from '../SbScroll';
import { SbText } from '../SbText';
import './SbTable.css';

export interface SbTableColumn<Row> {
  /** Tells the columns apart. */
  key: string;
  /** The column's header; on a phone, the label over the value. */
  header: string;
  /** Numbers go at the end. @default 'start' */
  align?: 'start' | 'end';
  /** The row's main value: its row header, and the first line on a phone. @default the first column */
  primary?: boolean;
  /** The cell's content. */
  render: (row: Row) => ReactNode;
}

export interface SbTableProps<Row> extends Omit<HTMLAttributes<HTMLDivElement>, 'children'> {
  /** The table's name, read out; the card around it shows the heading. */
  caption: string;
  /** The columns, in order. */
  columns: SbTableColumn<Row>[];
  /** The data. */
  rows: Row[];
  /** A row's identity. */
  rowKey: (row: Row) => string;
  /** A last column of buttons; its header is read out only. @default undefined */
  action?: { header: string; render: (row: Row) => ReactNode };
  /** The root element. @default undefined */
  ref?: Ref<HTMLDivElement>;
}

/** A table; at phone width, stacked rows (RESPONSIVE.md). */
export function SbTable<Row>({ caption, columns, rows, rowKey, action, ...rest }: SbTableProps<Row>) {
  const phone = useSbWidth() === 'phone';
  const primary = columns.find((column) => column.primary) ?? columns[0];

  return (
    <SbBox {...rest} data-component="SbTable">
      {phone ? (
        <ul role="list" aria-label={caption}>
          {rows.map((row) => (
            <li key={rowKey(row)} data-part="row">
              <SbBox data-part="content" direction="column" gap="xs" grow className="min-w-0">
                <SbText as="div" variant="title" data-part="primary">
                  {primary?.render(row)}
                </SbText>
                <dl>
                  {columns
                    .filter((column) => column !== primary)
                    .map((column) => (
                      <SbBox key={column.key} direction="column" gap="2xs">
                        <dt>
                          <SbText variant="label" tone="description">
                            {column.header}
                          </SbText>
                        </dt>
                        <dd className="text-sb-body-md">{column.render(row)}</dd>
                      </SbBox>
                    ))}
                </dl>
              </SbBox>
              {action && <div data-part="action">{action.render(row)}</div>}
            </li>
          ))}
        </ul>
      ) : (
        <SbScroll axis="x">
          <table>
            <caption className="sr-only">{caption}</caption>
            <thead>
              <tr>
                {columns.map((column) => (
                  <th key={column.key} scope="col" data-align={column.align ?? 'start'}>
                    <SbText variant="label" tone="description">
                      {column.header}
                    </SbText>
                  </th>
                ))}
                {action && (
                  <th scope="col" data-align="end">
                    <span className="sr-only">{action.header}</span>
                  </th>
                )}
              </tr>
            </thead>
            <tbody>
              {rows.map((row) => (
                <tr key={rowKey(row)}>
                  {columns.map((column) => {
                    const Cell = column === primary ? 'th' : 'td';
                    return (
                      <Cell
                        key={column.key}
                        scope={column === primary ? 'row' : undefined}
                        data-align={column.align ?? 'start'}
                        className="text-sb-body-md"
                      >
                        {column.render(row)}
                      </Cell>
                    );
                  })}
                  {action && <td data-align="end">{action.render(row)}</td>}
                </tr>
              ))}
            </tbody>
          </table>
        </SbScroll>
      )}
    </SbBox>
  );
}
