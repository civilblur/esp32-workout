# SbTable

Rows of the same facts. Layer: composites.

```tsx
<SbTable caption={copy.sessions} columns={columns} rows={log} rowKey={(s) => s.id}
  action={{ header: copy.action, render: (s) => <SbButton … /> }} />
```

- `columns`: `SbTableColumn<Row>`; `primary` is the row header, `align="end"` for numbers.
- `caption` and `action.header` are read out only. Cells stay on one line; a narrow table scrolls sideways.
- At phone width (`useSbWidth`, so under an `SbWidthProvider`): a list; the primary value first, the other columns
  as label over value, the action at the end.
- Types: `SbTableProps` (`SbTable.tsx`).
