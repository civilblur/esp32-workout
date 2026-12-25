# SbConfirm

Asks before an action. Layer: composites.

```tsx
<SbConfirm open={asking} title={copy.deleteTitle(name)} description={copy.deleteLine} confirmLabel={copy.delete}
  busy={deleting} onConfirm={remove} onCancel={() => setAsking(false)} />
```

- `alertdialog`: CANCEL (catalog `confirm.cancel`) and the named action; no ×. CANCEL has the focus first.
- Escape and the back gesture are CANCEL. The owner closes the box after `onConfirm`.
- `busy`: the action ignores further clicks; CANCEL still closes the box and does not stop the action.
- Types: `SbConfirmProps` (`SbConfirm.tsx`).
