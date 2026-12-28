// Where a select's popover goes: under its field, or over it where there is more room above.

/** The room between the field and the popover, and kept clear at the window's edges. */
export const POPOVER_GAP_PX = 4;
export const POPOVER_EDGE_PX = 8;
/** Eight 44 px rows and the 1 px lines: taller, it scrolls. */
export const POPOVER_MAX_PX = 8 * 44 + 2;
/** 14rem: a narrow field's popover still has room for its words. */
export const POPOVER_MIN_WIDTH_PX = 224;

export interface SbPopoverPlace {
  /** From the window's top, or `bottom` from its bottom, in px. */
  top?: number;
  bottom?: number;
  left: number;
  width: number;
  maxHeight: number;
}

interface Box {
  top: number;
  bottom: number;
  left: number;
  width: number;
}

/** The content box a field is in (the closest `data-bounds`), from the window's left: the popover stays inside. */
export interface SbPopoverBounds {
  left: number;
  right: number;
}

/**
 * `wantPx`: the list's full height; `naturalPx`: its width with every label on one line; `extraPx`: what the popover
 * holds beside the rows (a search field, segments, a notice, its own border lines), which never scrolls: `maxHeight`
 * is the rows' alone. `bounds`: the field's panel (else the window): wider than the field, the popover stays inside it.
 */
export function placePopover(
  field: Box,
  view: { width: number; height: number },
  wantPx: number,
  naturalPx = 0,
  extraPx = 0,
  bounds?: SbPopoverBounds,
): SbPopoverPlace {
  const want = Math.min(wantPx, POPOVER_MAX_PX) + extraPx;
  const below = view.height - field.bottom - POPOVER_GAP_PX - POPOVER_EDGE_PX;
  const above = field.top - POPOVER_GAP_PX - POPOVER_EDGE_PX;
  const down = below >= want || below >= above;
  // Inside the window, and inside the panel where the field is in one.
  const start = Math.max(POPOVER_EDGE_PX, bounds?.left ?? 0);
  const end = Math.min(view.width - POPOVER_EDGE_PX, bounds?.right ?? view.width);
  // As wide as the field, or as its longest label needs (a label on one line reads at a glance), inside both.
  const width = Math.min(Math.max(field.width, POPOVER_MIN_WIDTH_PX, naturalPx), Math.max(field.width, end - start));
  const left = Math.max(start, Math.min(field.left, end - width));
  const maxHeight = Math.max(0, Math.min((down ? below : above) - extraPx, POPOVER_MAX_PX));
  return down
    ? { top: field.bottom + POPOVER_GAP_PX, left, width, maxHeight }
    : { bottom: view.height - field.top + POPOVER_GAP_PX, left, width, maxHeight };
}
