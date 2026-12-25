import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { render, screen, within } from '@testing-library/react';
import { SbWidthProvider } from '../../foundation/width';
import { setTestWidth } from '../../../../test/setup';
import { SbTable, type SbTableColumn } from './SbTable';

interface Row {
  id: string;
  date: string;
  routine: string;
  sets: number;
}

const columns: SbTableColumn<Row>[] = [
  { key: 'routine', header: 'ROUTINE', render: (row) => row.routine },
  { key: 'date', header: 'DATE', primary: true, render: (row) => row.date },
  { key: 'sets', header: 'SETS', align: 'end', render: (row) => row.sets },
];

const rows: Row[] = [
  { id: 'a', date: '23 Dec', routine: 'Routine B', sets: 18 },
  { id: 'b', date: '21 Dec', routine: 'Routine A', sets: 12 },
];

const table = (
  <SbWidthProvider>
    <SbTable
      caption="Sessions"
      columns={columns}
      rows={rows}
      rowKey={(row) => row.id}
      action={{ header: 'Action', render: (row) => <button type="button">Hide {row.date}</button> }}
    />
  </SbWidthProvider>
);

test('a real table: caption, column headers, the primary cell as the row header', () => {
  render(table);
  const element = screen.getByRole('table', { name: 'Sessions' });
  expect(element.closest('[data-component="SbScroll"]')).toHaveAttribute('data-axis', 'x');
  expect(screen.getAllByRole('columnheader').map((th) => th.textContent)).toEqual(['ROUTINE', 'DATE', 'SETS', 'Action']);
  expect(screen.getByText('Action')).toHaveClass('sr-only');
  expect(screen.getAllByRole('rowheader').map((th) => th.textContent)).toEqual(['23 Dec', '21 Dec']);
  expect(screen.getByRole('columnheader', { name: 'SETS' })).toHaveAttribute('data-align', 'end');
  expect(screen.getByRole('cell', { name: '18' })).toHaveAttribute('data-align', 'end');
  expect(screen.getByRole('button', { name: 'Hide 23 Dec' })).toBeInTheDocument();
});

test('table stacks rows on a phone', () => {
  setTestWidth(390);
  render(table);
  expect(screen.queryByRole('table')).toBeNull();
  const items = within(screen.getByRole('list', { name: 'Sessions' })).getAllByRole('listitem');
  expect(items).toHaveLength(2);
  const first = items[0]!;
  expect(first.querySelector('[data-part="primary"]')).toHaveTextContent('23 Dec');
  expect(within(first).getAllByRole('term').map((dt) => dt.textContent)).toEqual(['ROUTINE', 'SETS']);
  expect(within(first).getAllByRole('definition').map((dd) => dd.textContent)).toEqual(['Routine B', '18']);
  expect(within(first).getByRole('button', { name: 'Hide 23 Dec' }).closest('[data-part="action"]')).not.toBeNull();
});

test('turns into a table again as the page widens', () => {
  setTestWidth(390);
  render(table);
  setTestWidth(700);
  expect(screen.getByRole('table')).toBeInTheDocument();
});

test('cells stay on one line, so a narrow table scrolls instead of wrapping dates', () => {
  const css = readFileSync(join(import.meta.dirname, 'SbTable.css'), 'utf8');
  expect(css).toMatch(/\] th,\s+\[data-component="SbTable"\] td \{[^}]*white-space: nowrap;/);
});

test('without a primary column the first one leads, and without an action there is no column for it', () => {
  setTestWidth(390);
  render(
    <SbWidthProvider>
      <SbTable caption="S" columns={[columns[0]!, columns[2]!]} rows={rows} rowKey={(row) => row.id} />
    </SbWidthProvider>,
  );
  expect(screen.getAllByRole('listitem')[0]!.querySelector('[data-part="primary"]')).toHaveTextContent('Routine B');
  expect(document.querySelector('[data-part="action"]')).toBeNull();
});
