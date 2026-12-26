# SbLayer

A look or a quick choice over the page (DESIGN-LANGUAGE "Close or back"). Layer: composites.

```tsx
<SbLayer open={pairing} title={copy.pairTitle} onClose={() => setPairing(false)}>…</SbLayer>
```

- A native modal `<dialog>`, mounted while `open`: the page behind is inert, and the focus returns to what had it.
- × (named by the catalog's `layer.close`), Escape and the back gesture call `onClose`; a click outside does nothing,
  but for a panel at an edge.
- `side`: `end` is a list's editor panel from the right over the list (28rem, `--sb-width-panel`, at most the window
  less the menu rail), `start` the menu rail's menu from the left (220 px). Full height, opaque, a line on its inner
  edge; a press begun and ended on the scrim beside it calls `onClose` too (a text selection dragged out onto it
  does not). It comes in from its edge (a short shift); with reduced motion it is there at once. On a phone it is the
  whole screen as every layer is.
- The page behind does not scroll. The body scrolls; `footer` stays under it. On a phone (`useSbWidth`) it fills the screen.
- Behaviour: `foundation/useModalDialog.ts`. Types: `SbLayerProps` (`SbLayer.tsx`).
