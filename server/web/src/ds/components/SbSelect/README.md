# SbSelect

One of a list, in a field: the field shows the chosen option and opens the list. Layer: composites.

```tsx
<SbField label={copy.primary}>
  <SbSelect value={primary} onValueChange={setPrimary} options={groups} />
</SbField>
```

- Inside `SbField`, which names it (`role="combobox"`, the label) and describes it. Controlled: `value`,
  `onValueChange`; `options`: `SbOptionItem[]` (`disabled`; `start`, a free slot before the label, an icon, shown in
  the row and, chosen, in the field).
- From 600 px the list is a popover under the field, its rows scrolling, as long as two rows fit there (over it only
  where they don't and there is more room above; up and down it stays over the field's scroller, so not over a bar
  under it), as wide as the field, at
  least 14rem, or as its longest label needs on one line, in the top layer so no scroller or layer cuts it; past eight
  rows it scrolls. Wider than the field, it stays inside the window and the content box of the closest `data-bounds`
  box around the field (SbCard's body). On a phone it is a sheet: a modal layer 12 px from every edge, the field's
  label and × in its header, 56 px rows.
- The list box pattern: on the field ↓, ↑, Enter, Space or a letter open it; in the list ↓ ↑ (past an unavailable
  option), Home, End and typed letters move (a space while typing is part of the word), Enter or Space picks and
  closes, Escape closes. A press outside closes the popover (the focus goes to what was pressed, or back to the field
  when that takes none), Tab closes it and goes on from the field; × or the back gesture closes the sheet. The focus
  comes back to the field. The chosen option is `aria-selected`, the moved-to one `aria-activedescendant` and has the pressed fill.
- `placeholder`: shown dim in the field while no option is chosen.
- Several of a list (DESIGN-LANGUAGE "Several of a select"): `values` and `onValuesChange` in place of `value` and
  `onValueChange` (`SbSelectSeveralProps`), the field showing `summary` (read out as `summaryLabel` where given). Each
  row has an 18 px checkbox (`box`) before its label in place of the check after it, and the list is
  `aria-multiselectable`: a pick (press, Enter, Space) ticks or unticks the row and the list stays open; Escape, a
  press outside or Tab closes it. A pinned option with the value `''` is none of them: ticked while none is, a pick on
  it unticks all. `headNote`: a line at the list's top, under the search field (why some rows are off).
- `name`: a hidden input sends the value with a form. `disabled`: it opens nothing; the value still reads, dim
  (description, AA), only the line and chevron faint.
- An option's `description` is a dim second line under its label, and `end` a short text at the row's end before the
  check (a state); both only in the list, the field shows the label alone.
- `filterable`: a search field heads the list and takes the focus when it opens; typing narrows the rows to those
  whose label or description holds the text (case and outer spaces ignored), ↓ ↑ move in what is left
  (`aria-activedescendant` on the search field), Enter picks, Escape closes. Nothing left: "Nothing matches". Its rows
  have a line over each (`WebSettings.dc.html`), and the chosen one the fill too.
- `segmentOptions` (with `segmentValue`, `onSegmentValueChange` and its name `segmentLabel`): a segmented switch
  between the search field and the rows; the app narrows `options` by it.
- `loading` shows "Loading…" in place of the rows; `notice` shows the app's own line there (`noticeTone`
  `description` or `warning`), with a button under it when `noticeActionLabel` and `onNoticeAction` are given.
  An option marked `pinned` (NONE) stays above the notice, so a stored choice can still be cleared. Escape closes the
  popover from anywhere in it (the segments, the notice's button). The popover counts the search field, segments,
  notice and its own border in its height (`placePopover`'s `extraPx`): they choose the side, and the rows scroll in what is left.
- Files: `SbSelect.tsx` (the field and its keys), `listFrame.tsx` (search, segments, notice), `listLayers.tsx` (the
  popover and the sheet), `place.ts`.

```tsx
<SbField label={copy.mediaPlayer}>
  <SbSelect
    filterable
    value={player}
    onValueChange={setPlayer}
    options={players} // { value, label, description: entity id, end: state }
    segmentOptions={kinds}
    segmentValue={kind}
    onSegmentValueChange={setKind}
    segmentLabel={copy.kinds}
    loading={!players}
  />
</SbField>
```
- Motion: the popover fades in (only with `prefers-reduced-motion: no-preference`); the sheet moves as every layer.
- Placement: `place.ts`. Types: `SbSelectProps` (`SbSelect.tsx`), `SbOptionItem` (`SbField`).
