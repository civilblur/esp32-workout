// Stroke paths on a 24 × 24 field. The navigation icons are `WebDashboard.dc.html`'s `icons`; the rest are the web
// mockups' inline SVGs, except `search` and `logout`, which no mockup draws.
export const iconPaths = {
  dashboard: 'M4 20V10M10 20V4M16 20v-7M22 20H2',
  stats: 'M2 18l6-6 4 4 9-9M15 7h6v6',
  routines: 'M5 6h14M5 12h14M5 18h9',
  exercises: 'M6 7v10M18 7v10M3 10v4M21 10v4M6 12h12',
  equipment: 'M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18zM12 9.5a2.5 2.5 0 1 0 0 5a2.5 2.5 0 1 0 0-5z',
  settings: 'M4 7h10M18 7h2M4 17h4M12 17h8M16 5v4M10 15v4',
  more: 'M4 12a1.5 1.5 0 1 0 3 0a1.5 1.5 0 1 0-3 0zM10.5 12a1.5 1.5 0 1 0 3 0a1.5 1.5 0 1 0-3 0zM17 12a1.5 1.5 0 1 0 3 0a1.5 1.5 0 1 0-3 0z',
  plus: 'M12 4v16M4 12h16',
  close: 'M6 6l12 12M18 6L6 18',
  // `WebTablet.dc.html`'s menu rail.
  menu: 'M4 7h16M4 12h16M4 17h16',
  back: 'M15 5l-7 7 7 7',
  forward: 'M9 5l7 7-7 7',
  up: 'M12 19V5M6 11l6-6 6 6',
  down: 'M12 5v14M6 13l6 6 6-6',
  search: 'M11 4a7 7 0 1 0 0 14a7 7 0 1 0 0-14zM16 16l4 4',
  play: 'M7 5l12 7-12 7z',
  check: 'M4 12.5l5 5L20 6.5',
  warning: 'M12 3l10 18H2zM12 10v5M12 18v.5',
  remove: 'M5 12h14',
  reorder: 'M8 20V4M4 8l4-4 4 4M16 4v16M12 16l4 4 4-4',
  // WebRoutineEditor's six-dot handle: dots as strokes, filled by the 1.5 line.
  branch: 'M3 12h6M9 12l5-6h7M9 12l5 6h7',
  drag: 'M8.3 6a.7.7 0 1 0 1.4 0a.7.7 0 1 0-1.4 0zM14.3 6a.7.7 0 1 0 1.4 0a.7.7 0 1 0-1.4 0zM8.3 12a.7.7 0 1 0 1.4 0a.7.7 0 1 0-1.4 0zM14.3 12a.7.7 0 1 0 1.4 0a.7.7 0 1 0-1.4 0zM8.3 18a.7.7 0 1 0 1.4 0a.7.7 0 1 0-1.4 0zM14.3 18a.7.7 0 1 0 1.4 0a.7.7 0 1 0-1.4 0z',
  logout: 'M14 4H5v16h9M10 12h10M16 8l4 4-4 4',
  // `WebSession.dc.html`'s split LOG button: its chevron part (a menu opens above, or is open) and UNDO.
  // `WebExercises.dc.html`'s CHOOSE PICTURE.
  upload: 'M12 16V4M7 9l5-5 5 5M4 20h16',
  chevronUp: 'M6 15l6-6 6 6',
  chevronDown: 'M6 9l6 6 6-6',
  undo: 'M9 14L4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3',
  // `WebSession.dc.html`'s how-to button and WEIGHT's dumbbell button.
  note: 'M6 3h8l4 4v14H6zM14 3v4h4M9 12h6M9 16h6',
  dumbbell: 'M3 9v6M6.5 6v12M17.5 6v12M21 9v6M6.5 12h11',
  // The equipment's kinds (DESIGN-LANGUAGE "Equipment icons", `web-followups-2.html`); `dumbbell` is the one above.
  barbell: 'M1 12h22M3.5 8.5v7M5.5 6.5v11M18.5 6.5v11M20.5 8.5v7',
  bodyweight: 'M12 2.5l1.75 1v2L12 6.5l-1.75-1v-2zM5 9.5h14M12 9.5v6M12 15.5l-3.5 6M12 15.5l3.5 6',
  machine: 'M3 21h18M5 21V3h14v18M12 3v8M9 11h6v8H9zM9 15h6',
  // The web media bar (`WebSession.dc.html`): the transport, the trigger buttons' glyphs (the workout music one's
  // music, the others' bolt, as MUSIC's TRIGGERS on the board) and volume.
  previous: 'M6 6v12M18 6l-9 6 9 6z',
  next: 'M18 6v12M6 6l9 6-9 6z',
  pause: 'M9 6v12M15 6v12',
  music: 'M3 6h11M3 11h11M3 16h6M17 17V6l4-1M17 17a2 2 0 1 1-4 0 2 2 0 0 1 4 0z',
  bolt: 'M13 3L5 14h6l-1 7 8-11h-6z',
  volume: 'M4 9v6h4l5 4V5L8 9zM16 9a4 4 0 0 1 0 6M18.5 6.5a7.5 7.5 0 0 1 0 11',
} as const;
