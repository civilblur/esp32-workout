# Vocabulary registry

Every name is built from these terms. Add a term here, with its meaning, in the change that first uses it. A term's
meaning never changes.

## Grammar

- Token: `--sb-{category}-{role}[-{variant}][-{state}][-{property}]`; component token
  `--sb-{component}[-{part}]-{property}`.
- Prop: `[function][region…][bound][Base][target]`, or a standalone state adjective.
- Component `Sb{Noun}`; its props `Sb{Component}Props`; a shared union `Sb{Noun}`; a prop mixin `Sb{Concern}Props`.
- Files: `components/SbX/` holds `SbX.tsx`, `SbX.css`, `index.ts`, `README.md`, `SbX.test.tsx`, `SbX.examples.tsx`.
- DOM: `data-component="SbX"`, `data-part="{part}"`, `data-{state}` present or absent.
- Utility: `{css-property}-sb-{token suffix}` (`p-sb-md`, `bg-sb-surface`, `text-sb-body-md`).

## Token categories

| Term | Meaning |
| --- | --- |
| `color` | A colour role |
| `space` | A spacing step (utilities use it as Tailwind `spacing`) |
| `text` | A text size step |
| `type` | A typography role: size, weight, leading, tracking, case |
| `gradient` | One of the allowed gradients |
| `duration` | A motion duration: how long one motion takes |
| `delay` | How far apart the parts of one motion start |
| `easing` | A motion's curve (`cubic-bezier`) |
| `width` | The widest a page (`page`) or a layer (`layer`) grows |
| `opacity` | An alpha a colour is mixed with |
| `font` | The font family |

## Token properties

`size`, `weight`, `leading` (line height), `tracking` (letter spacing), `case` (`uppercase` or `none`), `family` (of
`font`).

## Text steps (ruling W4)

One scale, in rem; a type role's step is the text size of that name. `md` is 15 px here, not 16.
Tailwind's default text sizes are cleared.

| `xs` | `sm` | `md` | `lg` | `xl` | `2xl` | `3xl` |
| --- | --- | --- | --- | --- | --- | --- |
| 12 px | 14 px | 15 px | 18 px | 32 px | 40 px | 72 px |

## Type roles

| Name | Meaning | Size / weight, case |
| --- | --- | --- |
| `label-xs` | Label | 12 / 500, UPPERCASE, 0.14em |
| `label-sm` | Button | 14 / 500, UPPERCASE, 0.12em |
| `body-md` | Details, sublines | 15 / 400 |
| `title-lg` | List row title | 18 / 400 |
| `headline-xl` | Page title | 32 / 300, UPPERCASE, 0.04em |
| `display-2xl` | Readout | 40 / 300, tabular |
| `display-3xl` | Hero number | 72 / 300, tabular |

## Space steps (ruling W5)

| `2xs` | `xs` | `sm` | `md` | `lg` | `xl` |
| --- | --- | --- | --- | --- | --- |
| 4 px | 8 px | 12 px | 16 px | 24 px | 32 px |

## Motion steps

Durations: `short` (150 ms), `medium` (300 ms), `long` (600 ms: the scan line only, DESIGN-LANGUAGE "Motion").
Delays: `stagger` (40 ms, between a page's sections), `wave` (6 ms, between a chart's columns or points).
Easings: `enter` (slows into place), `exit` (speeds away), `move` (from one place to another), `settle` (slows into
place as the device's plates do: cubic ease-out, the dumbbell drawing's plates).

## Token roles

| Term | Meaning |
| --- | --- |
| `surface` | The page background |
| `on-surface` | Primary text on `surface` (`on-X`: a foreground that meets contrast on `X`) |
| `description` | Dim text |
| `outline` | Lines and dividers |
| `accent` | What matters now: marks and fills |
| `strong` | Variant: the form of a role that is safe for text (`accent-strong`) |
| `container` | Variant: the tinted fill of a role (`accent-container`) |
| `warning` | A reminder, refusal or error |
| `disabled` | Unavailable: tracks, disabled marks, scroll thumb |
| `hover` | A pointer over a control (`opacity-hover`: the state layer's tint) |
| `scrim` | The veil behind a layer |
| `heat-day` | A training day's share of `on-surface` in the heat map |
| `heat-empty` | A day without training, likewise |
| `band` | The tint behind the highlighted bar |
| `picture-fill` | The fill of an exercise picture's end pose (share of `accent`) |
| `picture-grid` | An exercise picture's grid, likewise |
| `picture-ghost` | An exercise picture's dashed start pose (share of `on-surface`) |
| `group` | A muscle group's colour; the key follows (`color-group-chest`) |
| `gradient` | See the categories |
| `fade` | An angled fade of a fill (`gradient-accent-fade`) |
| `area` | The top-down fill under a chart line (`gradient-accent-area`) |

## Group keys

`shoulders`, `traps`, `chest`, `back`, `core`, `glutes`, `forearms`, `calves`, `biceps`, `triceps`, `quads`,
`hamstrings`: the muscle groups. Their hues (`blue`, `orange`, `violet`, `yellow`, `magenta`, `green`) are source
names only and never appear in a token name.

## Layers

| Term | Owns |
| --- | --- |
| `foundation` | Tokens, types, mixins, contexts, overlays |
| `primitives` | Exactly one token family each |
| `elements` | One interactive or indicating job |
| `shells` | A slot grammar; presentation and visual states only |
| `composites` | Behaviour: selection, keyboard, focus, open state |
| `layouts` | Page geometry and app chrome |

`SbComponentLayer` is the type of these names. A "layer" on screen is `SbLayer`, the component.

## Props

**Bases:** `size`, `variant`, `color`, `radius`, `elevation`, `gap`, `align`, `justify`, `direction`, `orientation`,
`overflow`, `wordBreak`, `width`, `height`, `label`, `description`, `title`, `value`, `open`, `checked`, `expanded`,
`pressed`, `placement`, `layout`, `tone`, `cut`, `fill`, `outline`, `axis`, `level`, `name`, `icon`, `error`, `unit`,
`options`, `chevron`, `step`, `format`, `footer`, `caption`, `columns`, `rows`, `action`.

| Term | Meaning |
| --- | --- |
| `variant` | Visual style or emphasis, never behaviour |
| `size` | Dimensional step, never a width limit |
| `direction` | Flex flow of a container's children |
| `orientation` | The component's own axis |
| `layout` | With a region: how two inner regions relate |
| `placement` | With a region: where a sub-element sits (`start`, `end`, `top`) |
| `align`, `justify` | Cross-axis, main-axis alignment (`SbActionGroup` `align`: where the actions sit along the row) |
| `tone` | Which colour role a text takes (`default`, `description`, `accent`, `warning`, or `inherit`: the colour of the control around it) |
| `cut` | The 45° cut corner of a surface, on or off |
| `fill` | A surface's background: none, the accent container or the accent fade |
| `outline` | As a prop: a surface's 1 px line, on or off |
| `axis` | Which way a region scrolls: `y`, `x` or `both` |
| `level` | A heading's rank in the page's outline: 1, 2 or 3 |
| `name` | Which icon (on a form control it is HTML's `name`) |
| `icon` | The icon a control shows; `iconStart`: the one before its text; `iconSize`: its size step |
| `ariaLabel` | The read-out name, where the visible label is not enough |
| `error` | What is wrong with a field's value |
| `unit` | The small word or sign after a value |
| `options` | A select's choices (`SbOptionItem`) |
| `values` | The ticked options of a select of several (`SbSelect`; with `onValuesChange`) |
| `summary` | What the field of a select of several shows: the app's words for what is ticked (`summaryLabel`: read out in its place) |
| `headNote` | A line at the top of a select's list, under its search field |
| `chevron` | The `›` of a row that opens something |
| `step` | How far one press of a stepper goes |
| `stepTo` | A function giving where one press of a stepper goes from a value, lower or higher, when the numbers are not evenly apart |
| `grows` | A text area's height follows its text, from its `rows` up |
| `format` | A function turning a value into its text |
| `caption` | A table's read-out name |
| `columns`, `rows` | A table's columns (`SbTableColumn`) and data |
| `rowKey` | A function giving a row's identity |
| `key`, `header`, `primary` | A column's identity, header text, and whether it is the row's main value |
| `footer` | The free slot fixed under a layer's body |
| `lessLabel`, `moreLabel`, `confirmLabel` | The names of the −, + and action buttons (regions `less`, `more`, `confirm`) |
| `menu` | A split button's menu: its items (`role="menuitem"`) in a free slot |
| `closeLabel` | The read-out name of a layer's ×, where "Close" does not say enough |
| `menuLabel` | The read-out name of a split button's chevron part and of its menu |
| `menuDisabled` | A split button's chevron part opens nothing |
| `coverFrom` | A function giving the row above a split button that its open menu must not cut |
| `titleLabel`, `titleLabelTone` | A label over a page's title (IN PROGRESS), and its colour role |
| `pill`, `hidePill` | The shell's session pill (`SbPill`: GLOSSARY "Session pill"), and a page whose top bar goes without it |
| `shortLabel` | What stands for a pill's `label` where a phone's bar has no room for it |

**Layouts:** `brand` (the product's name), `nav` (the side menu's items; `SbNavItem`), `phoneNav` (the tab bar's),
`navLabel`, `foot` (the free slot at the side menu's bottom), `current` (the item of the page shown), `href`,
`onNavigate` (a plain click on an internal link; `SbNavigate`), `mediaBar` (the shell's slot for the web media bar,
part `media-bar`), `back`, `breadcrumb` (`SbPageLink`; its `ariaLabel` is the link's read-out name; `labelHidden` on a
back link: the chevron alone), `status` (what is so about the page), `actions` (its free slot), `titlePlacement` (`hidden`, `bar`, `body`), `media` (a free slot for a picture or icon beside the title), `description` (the line
under the title), `bodyPx` (the body's side padding), `bodyPy` (a card body's padding above and below, `none`; a page
body's, medium and phone), `height` (a page's: `auto`, or `full`, as high as the shell's scroller). Parts: `side`,
`side-body`, `brand`, `nav`, `item`, `foot`, `tabs`, `content`, `bar`, `back`, `body`, `column`, `heading`,
`breadcrumb`, `end`, `status`, `titles` (the title with what stands above and under it), `headline` (the large title's
row over the content), `media`.

**Icon size steps:** `sm` 16 px, `md` 20 px, `lg` 24 px. **Icon names:** `SbIcon/paths.ts`.

**Component tokens:** `--sb-surface-cut-size` (the cut corner's side), `--sb-card-px` (a card's side padding, which its
rows reach across).

**Motion's custom properties** (set while a part moves): `--sb-page-section-delay` (a section's place in the page's
stagger; the parts inside start with it), `--sb-chart-wave` (a column's or square's step in a chart's wave),
`--sb-chart-along` (how far along the plot a point is, 0 to 1), `--sb-chart-delay` (when a chart's draw starts: a
short step into its section's fade),
`--sb-readout-count` (the figure a count-up shows) and `--sb-readout-count-end` (its value),
`--sb-app-shell-marker-offset` and `--sb-app-shell-marker-size` (the menu marker's place and size along the list),
`--sb-app-shell-marker-cross-offset` and `--sb-app-shell-marker-cross-size` (across it).

**Containers:** `sb-shell`: the app shell's width; shells pad more from 600 px of it.

**Field parts:** `control` (the input, text area or select's field), `content`, `value` and `body`, `header`, `title`
(a row's and a card's regions).

**Select** (`SbSelect`): parts `control` (the field), `start` (an option's free slot before its label, in its row and,
chosen, in the field), `value` (the chosen label), `placeholder` (what the field shows dim while none is chosen),
`chevron`, `box` (a select of several's checkbox before a row's label; `data-checked` when ticked), `note` (the
`headNote` line), `popover` (the list under the field), `sheet` (the
phone's layer), `header`, `option` (a row); `active` (`data-active`: the row the keys or the pointer moved to), `size`
(`data-size`: `md` popover rows, `lg` sheet rows), `search` (the filter field over the list), `segments` (the
switch between it and the rows), `notice` (what shows in place of the rows: loading, nothing matches, the app's own
line and its action), `label`, `description` and `end` (a row's name, its second line and the text at its end). Option
fields `start`, `description` (a dim second line in the list only), `end` (text at the row's end, before the check) and
`pinned` (kept beside a notice: NONE)
(`SbOptionItem`). Props `filterable` (the search field: typing narrows the rows by label or description),
`segmentOptions` / `segmentValue` / `onSegmentValueChange` / `segmentLabel`, `loading`, `notice` / `noticeTone` /
`noticeActionLabel` / `onNoticeAction`, `placeholder` (shown dim in the field while no option is chosen).

**Media bar** (`SbMediaBar`, GLOSSARY "Web media bar"): props `title`, `artist`, `isPlaying`, `positionS` and
`durationS` (the track's place and length, seconds), `volumePct`, `isAvailable` (the media player can be driven; the
brief's names, kept), `onPrevious`, `onPlayPause`, `onNext`, `onVolume`, `previousLabel`, `nextLabel`, `playLabel`
(play/pause's read-out name), `volumeLabel`, `volumeUnit`, `menuLabel` (⋯ and its menu), `triggers`
(`SbMediaBarTrigger`: `key`, `label`, `workoutMusic`, `busy`, `failed`), `statusTexts` (the lines `status` may show:
a wide bar keeps the song room for the widest on one line), `onTriggerClick`, `notice` and `noticeHref`
(why the bar is off, a link), `status` (`SbMediaBarStatus`: what stands in the song's lines a while). Parts
`transport`, `skip` (previous and next), `toggle` (play/pause), `ring-frame`, `track`, `ring` (the play ring) and
`disc`, `song`, `title`, `description`, `notice`, `trigger`, `volume`, `segments`, `value`, `more` (⋯), `menu`, `item`,
`menu-volume`, `measure` (every trigger button and status line drawn hidden, for its width; `data-label` names each
button), `status-text` (a status line in it); `playing` (`data-playing`), `progress` (`data-progress`: the ring's share, 0 to 1), `glyph-only`
(`data-glyph-only`: a trigger button drawn as its glyph alone, named by its label, at any width), `failed` (`data-failed`), `lit` (`data-lit`: a volume segment),
`live` (`data-live`: volume can be set), `tone` (`data-tone`: the second line's colour role). Icons `previous`,
`next`, `pause`, `music`, `bolt`, `volume`.

**Checkbox** (`SbCheckbox`): parts `box` (the 44 px target over the native input) and `mark` (the 18 px box and its
check).

**Composite parts:** `segment` (one of a segmented switch), `row`, `primary`, `action` (a stacked table row's).

**Split button** (`SbSplitButton`, GLOSSARY "Split button"): parts `bar` (the outlined accent bar), `action` (its main
part), `divider`, `trigger` (the chevron part) and `menu` (the menu above it); `open` (`data-open`: the menu is open).
Icons `chevronUp`, `chevronDown` (the chevron part shut and open) and `undo`.

**Session form's icons:** `note` (the how-to button) and `dumbbell` (WEIGHT's button on a dumbbell exercise).

**Equipment icons:** `dumbbell`, `barbell`, `bodyweight`, `machine`: the equipment's kinds (`EQUIPMENT`).

**Parts:** `frame` (a cut surface's line layer), `face` (the layer 1 px inside it). **Regions of a scroller:**
`viewport` (the element that scrolls; `viewportRef`).

**HTML's own names**, kept as they are: `as`, `className`, `ref`, `htmlFor`, `dateTime`, `type`,
`onClick`, `name` and `value` of a form control.

**Session pill** (`SbPill`: `label`, `shortLabel`, `href`, `ariaLabel`, `current`): parts `pill` (the top bar's),
`pill-words` and `pill-short` (its two forms), `pill-dot` and `pill-rule` (the side menu's dot column and the divider
under its item); `data-pill` (the menu item that is the pill; a top bar that holds it), `data-actions` (a top bar with
actions). The class `sb-pill-dot` is its dot.

**State layer:** the class `sb-state-layer` (hover, pressed and focus of a control); `sb-state-line` adds the hover
line (a 1 px accent line along a hovered or focused control's bottom edge).

**Menu rail and panels** (RESPONSIVE.md "Tablet"): shell parts `menu-button` (the rail's MENU), `menu` (the menu
layer) and `label` (an item's word); `SbLayer.side` (`start` | `end`: a panel at that edge); `useSbFits(minPx)`
(whether a width fits in an element: a list beside its editor); `--sb-width-panel` (an editor panel's 28rem).

**Motion:** `entering` (`data-entering`: a part's entrance runs), `leaving` (`data-leaving`: a closed layer's copy, its
scrim fading out), `instant` (`data-instant`: the menu marker placed by a resize, which moves at once), `side` (`data-side`: a layer at the window's `start` or `end`, a panel), `countUp` (a
readout's whole number counts up from 0 when it first shows). Parts: `marker` (the menu's sliding current mark), `scan`
(the one-shot scan line), `count` and `figure` (a counting readout's counter and its figure), `value` (a chart's value
label).

**Mixin props:** `p` (padding) and `m` (margin), followed by nothing (all), `x` or `y` (axis), `t`, `b`, `s` or `e`
(side: top, bottom, start, end); `wrap` (children go to more lines), `grow` (takes the free space), `gap`, `width`,
`maxWidth`. `page` and `layer` are the two `maxWidth` limits.

**Provider and examples:** `theme` (`dark`, `light`, or `system`: follow the preference), `messages` (overrides of the
catalog's texts), `children` (the free slot), `examples` (what a component shows in the showcase), `internal` (not
exported by the barrel), `showcase` (the development page rendering every example).

**Regions:** the component's own slot and part names (`label`, `description`, `content`, `header`, `footer`, `menu`,
`trigger`, `badge`, `action`, `start`, `end`, …).

**Bounds:** `min`, `max`. **Targets:** `Background`, `Text`, `Border`. Positions are logical: `start`, `end`.

**Functions:** `default` (uncontrolled initial value), `on{Base}Change` (state callback), `on{Noun}{Event}` (other
callbacks), `show` (opt-in visibility), `reserve` (keep space while empty), `render` (render override).

**Row sizes:** `size` of `SbListRow`: `md` 16 px label (the exercise list), `lg` 18 px. **Row tag:** `badgeLabel`, part
`badge`, plain text.

**Charts:** `weeks`, `points`, `bars` (a chart's data), `first`, `last` (a date axis's ends), `average`, `yFormat`
(`format` on the y axis), `selectedKey`, `onPointSelect`, `colorGroup` (the muscle group whose colour it takes).
`tooltipHidden`, `interactive` (`false`: a picture only), `onShownWeeksChange`; item fields `detail` and `label`.
Item fields: `start`, `days`, `fulfilled`, `futureFrom`, `current`, `marked`, `day`, `valueLabel`, `main`, `helping`.
Parts: `area`, `area-start`, `area-end`, `fill-start`, `fill-end`, `grid`, `baseline`, `cursor`, `line`, `average`,
`band`, `hit` (the larger pointer target), `helping`, `main`.

**Hidden:** `labelHidden` (read out, not shown).

**Data shapes:** `Sb{Noun}Item`.

**States:** `disabled`, `loading`, `busy` (`SbConfirm`: its action is running), `active`, `selected`, `dimmed`,
`required`, `readOnly`, `interactive`, `truncate` (one line, cut with an ellipsis), `tabular` (digits of equal width),
`sticky` (`SbCard`: its header stays at the top of its scroller while the body scrolls under it), `bounds`
(`data-bounds`: a box whose content box a popover opened in it stays inside; SbCard's body carries it, SbSelect looks
for it).
