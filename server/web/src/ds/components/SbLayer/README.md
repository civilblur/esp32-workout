# SbLayer

A look or a quick choice over the page (DESIGN-LANGUAGE "Close or back"). Layer: composites.

```tsx
<SbLayer open={pairing} title={copy.pairTitle} onClose={() => setPairing(false)}>…</SbLayer>
```

- A native modal `<dialog>`, mounted while `open`: the page behind is inert, and the focus returns to what had it.
- × (named by the catalog's `layer.close`), Escape and the back gesture call `onClose`; a click outside does nothing.
- The page behind does not scroll. The body scrolls; `footer` stays under it. On a phone (`useSbWidth`) it fills the screen.
- Behaviour: `foundation/useModalDialog.ts`. Types: `SbLayerProps` (`SbLayer.tsx`).
