import type { SbComponentLayer, SbExample } from '../../foundation/types';
import { SbWidthProvider } from '../../foundation/width';
import { SbBox } from '../SbBox';
import { SbButton } from '../SbButton';
import { SbTable, type SbTableColumn } from './SbTable';

export const layer: SbComponentLayer = 'composites';

const rows = [
  { date: '23 Dec', routine: 'Routine B', sets: 18, duration: '48 min' },
  { date: '21 Dec', routine: 'Routine A', sets: 15, duration: '41 min' },
];

type Row = (typeof rows)[number];

const columns: SbTableColumn<Row>[] = [
  { key: 'date', header: 'DATE', primary: true, render: (row) => row.date },
  { key: 'routine', header: 'ROUTINE', render: (row) => row.routine },
  { key: 'sets', header: 'SETS', align: 'end', render: (row) => row.sets },
  { key: 'duration', header: 'DURATION', align: 'end', render: (row) => row.duration },
];

const table = (
  <SbWidthProvider>
    <SbTable
      caption="Sessions"
      columns={columns}
      rows={rows}
      rowKey={(row) => row.date}
      action={{ header: 'Action', render: (row) => <SbButton variant="ghost" label="Hide" ariaLabel={`Hide ${row.date}`} /> }}
    />
  </SbWidthProvider>
);

export const examples: SbExample[] = [
  { name: 'a table', render: () => table },
  { name: 'stacked at phone width', render: () => <SbBox maxWidth="layer">{table}</SbBox> },
];
