# Changelog

## Unreleased

### Breaking Changes

- `SbField.Select` is gone: a choice from a list is `SbSelect` (composites), inside `SbField` as before:
  `<SbField.Select … />` → `<SbSelect … />`. The type `SbFieldSelectProps` is gone with it; `SbOptionItem` stays in
  `SbField` and takes `start`.
- The framework's layer type `SbLayer` is now `SbComponentLayer` (`SbLayer` is the layer component):
  `export const layer: SbLayer` → `export const layer: SbComponentLayer`.

### Removed

- ALARM STOPS AFTER's `Never` (owner 2026-12-28: "the never should not be an option"): 5 s, 10 s or 30 s only; a stored
  `rest_alarm_stop_s` of 0 reads as 10, like any value the web does not know, and is written back as it was until
  another stop is picked. `REST_ALARM_STOPS` is `[5, 10, 30]`; the ring-until-tapped path (`EXTEND_MS`) is gone.
- Settings → HOME ASSISTANT's VOICE picker, and the `tts` picker list (`HaOptionKind` no longer has `tts`): SPEAKER
  plays the rest alarm sound, not a spoken message (owner 2026-12-28). `HaSettings.haRestAlarmVoice` is gone; an older
  record's `ha_rest_alarm_voice` stays in `extra`, written back as it was.

- The session form's "The screen may sleep. Open the app at its https:// address to keep it on." (owner 2026-12-27:
  run locally over HTTP it kept nagging). The wake lock is still held where the browser allows it.

### Added

- Shared live state, web side: `rest_change` records (`RestChange`, `Snapshot.restChanges`) and `liveStateOf`, the
  server's L1–L7 decision (canonical session and twins, rest end, next exercise), with `nextExerciseId` and
  `sessionToJoin`. `restEndMs(last, ownSession, restS, changes)` adds every shown rest change; the session's legacy
  `rest` only lengthens. `restOf` takes the variant index instead of the rows.
- The session page and the session pill show the server's live state (`?live=1` on the changes stream; `live`
  messages parsed into `LiveState`) with this browser's own writes on top: `useShownLiveState()`, `shownLiveState` and
  `runningOf` (`model/shownLive.ts`). LOG SET joins the shown session (`LogSetRequest.joinSessionId`, `twins`); done
  counts, UNDO and the prefill take a session with its twins (`SessionGroup`). `LocalStore.removePending` takes the
  reply's `Confirmed` change number and `confirmed()` reads it; `Outbox.confirmedChangeNo()` / `confirmedSeen()`;
  `Replica.getDbId()`.
- The shown live state is the server's `live` state whenever no own write is uncovered, whatever the replica has
  pulled (SL7); a `live` message that lands while an outbox batch is in flight waits for its reply, so a `+1 MIN`
  never counts twice. It is worked out once per input change or second, not at every render (the sets are ordered once
  per snapshot). A `rest_change` without `session_id` counts; one without a whole `add_ms` is none. A waiting write
  the server already stored (another tab sent it, or its reply was lost) is covered once the replica holds that version
  at or below the `live` message's `change_no` (`ShownInput.held`), so it is not laid on top twice.
- The session page follows a later set logged on another device or tab: the selection moves to the shown live state's
  next exercise; not on the first load, a reload, an UNDO, its own sets or while a layer holds the row.
- `+1 MIN` writes one `rest_change` record (`{session_id, set_id, add_ms: 60000}`), never the session, so taps on two
  devices both count. The countdown redraws 15 ms after each turn of the second, as the board does.

- `model/text.ts` `cleanText`, `cleanLine`: an exercise's and a routine's texts are written cleaned to the server's
  content rules (`exerciseWrite`, `routineWrite`): a tab or line break in a one-line field is a space, `\r\n` is
  `\n` in a how-to or note, and the control and invisible characters the server refuses are dropped, so a pasted tab
  never gets an edit refused (plan 2 review finding 1).

- `SbStepper`: a held − or + repeats as the board's stepper does (400 ms, then a step every 150 ms; the release steps no
  more), and a tap on the value (or Enter) opens number entry with the phone's number keyboard, kept within the bounds
  and on the steps. `parse` reads the shown unit (`parseKg`, `parseRest`); `inputMode` picks the keyboard (F02).
- Offline stats (`model/localStats.ts`): when the stats routes can't be reached, Dashboard (THIS WEEK, TRAINING DAYS)
  and Stats (every card, SESSIONS, so past sessions too) show the same numbers worked out from the replica, waiting
  sets included (F04). `npm run test:server` checks them against `workoutd`'s own.
- While writes wait to be sent, the browser asks before a reload or a close (not when a worker serves the page and the
  outbox is on disk), and where no worker keeps the app the offline banner says "Offline: N changes waiting. Keep this
  page open until they are sent." (F03).
- An editor's SAVE with the server gone says "Not saved: offline. Keep this page open and it will save when the server
  is back.", keeps the draft and saves it once the server answers (Settings, Equipment, Exercises, routine editor,
  rotation; F08).
- Settings → HOME ASSISTANT → MEDIA → VOLUME LEVEL (GLOSSARY "Volume level", owner 2026-12-29/30): the entity whose
  level the media bar's volume shows; a slide still sets the VOLUME CONTROL. Empty: `Same as volume control`.
  `HaSettings.mediaVolumeLevel` (`media_volume_level`), `MediaEntities.level`.
- Settings → REST ALARM: one card for a rest's end (owner 2026-12-29, "structure this better"): SOUND (was TRAINING's
  REST ALARM), ALARM STOPS AFTER, HOME ASSISTANT (was REST ALARM ON HOME ASSISTANT) with NOTIFY ACTION beside NOTIFY
  and ALARM SPEAKERS beside SPEAKER (`RestAlarmSection`). HOME ASSISTANT's choices are grouped MEDIA and SCREEN.
- Web relative brightness (GLOSSARY): THIS SCREEN → `Dim this screen with the light`, per browser, off by default; a
  black layer (`WebDimmer`) dims the page by the relative brightness light, as the board's backlight curve would
  (`model/webDimming.ts`). It says `This browser only. Applies now.`, is off while no light is chosen (so is
  LIGHT'S STRONGEST, and RELATIVE BRIGHTNESS reads `Off`), follows another tab's choice at once (the `storage` event),
  shows no layer under `prefers-contrast: more` and fades only without `prefers-reduced-motion`.
- `SbMediaBar` under 900 px: every trigger button as its glyph, as many as fit (was the workout music one only).

- Settings → HOME ASSISTANT → ALARM SPEAKERS (owner 2026-12-29: "allow to select multiple speakers as multi-select
  checkbox in the dropdown"): several media players ticked in one list, at most 8; SPEAKER and SEND TEST play on each.
  The field reads the one name or `2 speakers`, the line under it names them all. `HaSettings.restAlarmSpeakers`
  (`rest_alarm_speakers`; an older record's `rest_alarm_speaker` reads as a list of one, and is written as the list's
  first). `HaSeveralPicker`; `SbSelect` takes `values`, `onValuesChange`, `summary`, `summaryLabel` and `headNote`.
- STOP TEST (owner 2026-12-29: "Allow to also stop the send test while it is still running"): SEND TEST reads STOP
  TEST for the test's 3 s once the server took it; a press stops it on every speaker
  (`POST /api/v1/ha/rest-alarm-test/stop`, `HaApi.restAlarmTestStop`), then `Stopped.`.
- SEND TEST plays 3 s of the sound (`testRingS`: never longer than ALARM STOPS AFTER; owner 2026-12-29: "keep the
  test short only then like 3s or so"), not ALARM STOPS AFTER.
- Settings → MCP TOKENS (`WebSettings.dc.html`, the mcp tweak; GLOSSARY "MCP token"): the tokens an AI assistant sends
  to the server's MCP endpoint, each with who made it and when it was last used; REMOVE asks first; NEW TOKEN makes
  one from a name and shows it once, with COPY TOKEN, the ready `claude mcp add` command (COPY COMMAND) and the address
  (COPY ADDRESS). Without a browser clipboard (plain HTTP) a COPY selects the text instead. The API client gains
  `mcpTokens`, `createMcpToken`, `removeMcpToken` and the types `McpTokenRow`, `NewMcpToken`. ACCOUNTS says that a
  password change and a removed account remove MCP tokens, and MCP TOKENS reads its list again after either.

- Settings → HOME ASSISTANT: PLAYBACK CONTROL and VOLUME CONTROL on a row of their own with MEDIA PLAYER, and ALARM
  SPEAKER beside REST ALARM ON HOME ASSISTANT's SPEAKER (owner 2026-12-29; GLOSSARY "Media entities", "Alarm
  speaker"). Each empty reads "Same as media player" (None with no media player), the first item of its list, which
  names the player it stands for (`HaPicker`'s `noneLabel`, `noneDescription`). The media bar sends play/pause, next
  and previous to the playback control and the volume to the volume control, whose level it shows; SEND TEST plays on
  the alarm speaker. `HaSettings` adds `mediaControl`, `mediaVolume`, `restAlarmSpeaker` (`media_control`,
  `media_volume`, `rest_alarm_speaker`; null: the media player), `mediaEntities` and `alarmSpeaker` resolve them;
  `HaFeedState.state` is `states`, by entity. Release note: a tab still on the older build, once the server watches a
  volume control of its own, takes the volume control's `ha_state` as the newest and shows no player until the media
  player's next one; reload the tab.
- Settings → HOME ASSISTANT can log in as another user while the server's env login is set (owner 2026-12-28): the
  LOGIN readout says "Server settings" or "Web app"; SWITCH USER opens the login form under the env login, its URL
  filled in (open at once after a refusal only the server's settings fix). A login made there takes the env login's
  place, also after a restart; its LOG OUT goes back to the env login (`logOutToEnvTitle`, `logOutToEnvBody`).
  After a refusal only the server's settings fix, LOG OUT says the server stays logged out (`logOutBlockedBody`).
  `GET /api/v1/ha` adds `env_login`, `env_username` and `env_login_blocked`; `from_env` now says the env login is the one in use.
  `HaLogin.test.tsx`.
- Settings → HOME ASSISTANT → REST ALARM ON HOME ASSISTANT: SEND TEST on SPEAKER plays TRAINING's REST ALARM sound (as
  edited) on the media player now, through the server (`HaApi.restAlarmTest`, `POST /api/v1/ha/rest-alarm-test`);
  the line says what is missing, now also a sound (REST ALARM Off). The rest alarm notes live in
  `protocol/rest-alarm-sounds.json`, shared with the server's WAV files.

- The web media bar (GLOSSARY "Web media bar", plan 6e; owner 2026-12-27, rulings R6, R19, R30) in the app's shell:
  previous, play/pause ringed by the track position, next, the song, the trigger buttons and volume as far as they
  fit, the rest in More music controls (⋯). A desktop (from 1280 px) has it always, a tablet while a session runs, a
  phone in the tab bar's place on the session page in a workout with a media player chosen; tablet and desktop none
  while neither a media player nor a trigger button is stored. Off notices link to Settings. It shows only what Home
  Assistant reports, live from the changes channel, which now gives `ha_status` and `ha_state` to `openChangesStream`'s
  `onHa`; `useHaLive()` (`src/model/useHaLive.ts`) and `HaStatusFeed`, which keeps Settings → HOME ASSISTANT live.
- `e2e/ha.spec.ts`: the Home Assistant screens in the browser, every state at 390, 768, 1024 and 1280 px, saved as
  screenshots for a visual review; Home Assistant mocked in the page, its own server on port 18793.
- The media bar's off notices lead to Settings → HOME ASSISTANT (`/settings#home-assistant`, scrolled into view);
  `useHash()` in the router. More music controls takes the arrow keys, Home and End.
- While the changes channel is down the media bar is off: `HaFeed.reset()` drops the last `ha_status` and `ha_state`
  (controls disabled, the position no longer counts), after a second's grace, so a return to the tab (which opens the
  channel anew at once) does not blink the bar off. The first `ha_status` of a channel opened again is laid over the
  status, then `GET /api/v1/ha` is read anew, so a change without a status of its own (such as `env_error`) shows in
  Settings and the bar, and a failed read still shows the new status; a read on its way when a live status comes no
  longer lands over it.
- `SbMediaBar` (composites), `SbAppShell`'s `mediaBar` slot, `SbPageLink.labelHidden` (the chevron alone, the session
  page's way to HOME), icons `previous`, `next`, `pause`, `music`, `bolt` and `volume`.
- Settings → HOME ASSISTANT (`WebSettings.dc.html`, plan 6e): the server's own Home Assistant login (STATUS, URL,
  USER NAME, LOG OUT with its confirm; the LOG IN form and the TWO-FACTOR CODE step; the env login's line, or why it
  was refused and what to do), the pickers NOTIFY ACTION, MEDIA PLAYER, REFERENCE LIGHT, PRESENCE SENSOR and VOICE,
  REFERENCE MAX, REST ALARM ON HOME ASSISTANT, the TRIGGER BUTTONS rows (LABEL, RUNS, WORKOUT MUSIC, ×; ADD TRIGGER
  BUTTON) and "Play workout music when a session starts", saved with the page's SAVE as the `ha_settings` and
  `trigger` records; UPDATE LISTS. `createHaApi` (`src/api/ha.ts`) for every `/api/v1/ha*` route.
- `SbSelect`: `filterable` (a search field over the list that narrows the rows by label or second line), segments
  between it and the rows (`segmentOptions`, `segmentValue`, `onSegmentValueChange`, `segmentLabel`), `loading`, and
  a `notice` in place of the rows with an optional action (`noticeTone`, `noticeActionLabel`, `onNoticeAction`).
  `SbOptionItem` takes `description` (a second line in the list), `end` (text at the row's end) and `pinned` (kept
  beside a notice). The popover counts the search field, segments and notice in its height (`placePopover` takes
  `extraPx`), and Escape closes it from anywhere in it. Existing selects are unchanged.
- `SbCheckbox` (elements): one native checkbox, its 18 px box and check, and its text.

- The session form has a dumbbell button beside the how-to button on a dumbbell exercise (owner 2026-12-27): it opens
  DUMBBELL LOAD for the weight set now, as WEIGHT's button does; ENTERED there still sets the form's weight.
- The dumbbell drawing (DUMBBELL LOAD, Equipment's LOAD A DUMBBELL) has a bracket under the grip that says what the
  handle weighs (`HANDLE 1.25 KG`), bare handle included (owner 2026-12-27).
- `SbSelect`: the select in the design language (owner 2026-12-27: "make them a custom popover instead. For mobile …
  almost like a dialog"): a popover under the field from 600 px, in the top layer; a sheet 12 px from every edge on a
  phone. The list box keys (arrows, Home, End, typed letters, Enter, Space, Escape, Tab), the focus back on the field,
  a hidden input for forms, the popover's fade only with motion. `SbOptionItem start`: an icon before an option's
  label, in its row and in the field. Every select of the app uses it.
- PRIMARY's options and SECONDARY's chips show their muscle group on the body map (`SbChip start`); EQUIPMENT's
  options and the exercise list's equipment column show the equipment's icon: new `SbIcon` names `barbell`,
  `bodyweight`, `machine` beside `dumbbell` (DESIGN-LANGUAGE "Equipment icons").
- Wide, with a list beside its editor (the exercises; a routine's rows and its selected exercise), the page holds still
  and the two are panes that each scroll (`app/pages/SidePanes.tsx`, `SbPage height="full"` now wide too, its body
  open at the foot): picking a row far down no longer moves the list, and the newly picked editor starts at its top.
  The exercise list's head stays at its pane's top (`SbCard sticky`). The routine's ROTATION and DELETE ROUTINE are in
  its pane, under the rows.
- The undo menu opens with nothing to undo: a greyed UNDO SET that says "No set of this exercise logged yet" and does
  nothing (`SbSplitButton`: an `aria-disabled` item leaves the menu open).
- The rest alarm rings, its sound again and again, until ALARM STOPS AFTER (new in Settings → TRAINING; the settings
  record's `rest_alarm_stop_s`: 5, 10 by default, 30 or 0 for Never, until a tap) has passed; a tap or a key on the
  page stops it sooner. `scheduleRestAlarm(kind, ctx, inS, forS)`, `ringPeriodS`.

- The dumbbell drawing's plates slide on and off when the load changes, as on the board (DESIGN-LANGUAGE "Motion (web
  app)", "Dumbbell plates"): `model/dumbbellMotion.ts` (the port of `ui_kit/dumbbell_motion.cpp`, its host tests
  ported one to one) played with the Web Animations API by `app/graphics/dumbbellPlates.ts`. Reduced motion shows the
  new load at once. `e2e/motion.spec.ts` records `Element.animate` and checks the plates on, off, retargeted mid-run,
  the exact end, and nothing with reduced motion.
- DUMBBELL LOAD's ENTERED is a stepper: − and + go to the next load the owned plates make (`findNextLoad`, the board's
  `find_next_load`) and set the form's weight; the layer stays.
- `SbStepper stepTo`: where a press goes when the numbers are not evenly apart.
- `DumbbellDrawing cropped`: the middle of the dumbbell at every width, as on a phone; DUMBBELL LOAD uses it, so its
  plates and their weights come out at the mockup's size on a wide page too (they were drawn at about 0.7). ENTERED
  stands over LOADED there, the stepper at the session form's width.
- The `settle` easing token (cubic ease-out, `--sb-easing-settle`), and `prefersMotion`, `durationValues` and
  `easingValues` in the barrel.
- The changes stream (`/api/v1/stream`): while logged in, the app pulls as soon as the server says something changed.
  The session page's 15 s refresh runs only while the stream is down.
- `SbSplitButton coverFrom`: the open menu covers whole rows above the bar.
- End to end: `e2e/session.spec.ts` walks logging on the web at both sizes (and runs the local store suite on IndexedDB
  in Chromium); `e2e/layout.spec.ts` checks the session and session detail pages, and the session page under the
  offline banner in short windows.
- Exercise picture upload: CHOOSE PICTURE in the exercise editor (and the routine editor's exercise fields) makes a
  square JPEG in the browser and uploads it; SAVE writes it as `picture_upload`, USE BUILT-IN / REMOVE PICTURE drop it.
  The web shows the upload wherever it shows an exercise's picture, the built-in one if it fails to load.
- The session detail page (`/sessions/<id>`), opened by a date in the Stats log: the sets by exercise with HIDE /
  UNHIDE per set and HIDE SESSION, and set corrections (WEIGHT, REPS, SAVE with "Unsaved changes"; the old set is
  hidden and a new one corrects it) in an editor beside the list, a panel, or a sub-view by width.
- The web outbox on screen: the offline banner counts what waits in this browser (and comes up as soon as a send gets
  no answer) and names refused writes, LOG OUT asks first while writes wait, the session page says when the browser
  can't keep sets offline, and the Stats log's HIDE / UNHIDE go through the outbox.
- The dashboard's split bar starts a session: its main part opens the session page (no forward chevron), and after a
  divider a chevron part opens OTHER ROUTINE (the other startable routines with their next variant). With a session
  running it opens `/session` and has no chevron part; neither part takes a tap before the outbox's first read.
- The session pill on every page while a session runs (`SbAppShell.pill`, `SbPage.hidePill`): the side menu's first
  item, else the top bar's end (the variant alone where a phone's bar has a back link or an action).
- A look layer on the session page no longer leaves its exercise selected once it is closed.
- The session page's look layers: HOW TO · the exercise (the note-icon button beside its name: picture, NOTE, STEPS;
  "No steps yet." with EDIT STEPS) and DUMBBELL LOAD (WEIGHT's button on a dumbbell exercise: the load, its drawing,
  and USE for the other load the owned plates make). Icons `note` and `dumbbell`. A layer's long title takes two lines
  at most. `SbLayer` takes `closeLabel`, and a passed `aria-label` names its dialog.
- The session page's rest block: the countdown over a progress line with `+1 MIN` (writes the session's `rest`), counting
  up in the accent past the end, gone past 9:59 over. The rest alarm picked in Settings is set on the Web Audio clock
  (never played more than 2 s late; "Tap anywhere to hear the rest alarm." until a tap turned sound on). The screen
  wake lock is held while the page is shown (where it cannot be had, nothing is said). Below 900 px the state
  stands in the bar when the records hold no routine for the running session.
- The session page (`/session`, `/session?routine=<id>&variant=<n>`; `src/app/pages/session/`): IN PROGRESS or NOT
  STARTED over the routine, the segmented variant switch, the exercises (set bars, variant tags) and the form (SET n OF
  m, WEIGHT and REPS, the split LOG button with UNDO in its menu). LOG SET, UNDO and a running session's variant go
  through the web outbox; LOG is inert for 1 s after a set and while a write is on its way. Wide (the menu rail's
  width too) the list and the form side by side; medium and phone the list scrolls over the form. While it is shown
  the replica is refreshed every 15 s (`useQuickRefresh`). Routes `session` and `session_detail` (`/sessions/<id>`,
  its page still to come). The page waits for the web outbox's first read (`OutboxState.ready`), so a session that
  waits only in this browser is seen running; below 900 px it takes the height the server banner leaves.
- `SbSplitButton` (composites): the main action and a chevron part that opens a menu above it (an outside tap, Escape,
  a second tap or an item closes it). Icons `chevronUp`, `chevronDown`, `undo`.
- `SbPage`: `titleLabel` and `titleLabelTone` (a label over a row-sized title, wide and in the top bar after `back`),
  `height="full"` (as high as the shell's scroller), `bodyPy`, and `SbPageLink.ariaLabel`.
- The session rules, ported from the board (`src/model/session.ts`): the exercise list, the selected exercise, the
  prefill, what a logged set writes, UNDO's set, the rest and its end, and a set correction. `Session.rest` and
  `LoggedSet.corrects`.
- The web outbox (`src/model/outbox.ts`): set and session writes are stored first (one transaction, merged per record:
  patch over patch, `rev` + 1) and shown over the replica, then sent in batches of at most 100, patched over the held
  record at send time; an entry leaves only when a reply confirms its `rev`, or as a refused write (422). Retries at 2,
  4, 8, 16, then every 30 s; 409 refreshes and sends once more; 413 halves; 401 waits for the next login. Sent when the
  app opens, on `online`, when the tab is visible and after each refresh; the tabs tell each other on the
  `sibyl-outbox` channel. `useOutbox()`, `useOutboxState()`, `LocalStore.mergePending`, `Replica.accept`,
  `showPending`, `heldRecord`.
- The replica cache (IndexedDB `sibyl-workout`; in memory in a browser without it): the app shows its records at once,
  pulls from the cached cursor, and opens with them when the server can't be reached. LOG OUT erases it.
  `src/model/localStore.ts` also holds the web outbox's stores.
- LOG OUT logs out in this browser at once, with or without the server, which is told when it next answers. A cache
  that cannot be erased (the database did not open, or refused) is not read again, and the login says so. Without the
  server the app opens only until the session ends (`expires_at_ms` from `/setup`, `/login`, `/me`).
- Server: a login or first-account setup ends the session of the cookie sent with it; `/setup`, `/login` and `/me` give
  the session's `expires_at_ms`.
- Server time: the API client reads every reply's `X-Server-Time-Ms`, and `src/model/serverClock.ts` gives `serverNow()`
  (the browser's clock plus the median of the last 5 offsets). `ApiClient.uploadPicture`, `pictureUrl`.
- Tablet (900–1279 px): the side menu folds to a 96 px menu rail (icons over 12 px labels) whose MENU opens the side
  menu itself as a layer from the left. Wherever a list and its editor do not fit side by side (the exercises under
  976 px of column, a routine's rows and selected exercise under 928 px) the editor is a panel from the right over the
  list, with its SAVE in its foot, instead of stacking far below it (`WebTablet.dc.html`). `SbLayer` `side`,
  `useSbFits`, `--sb-width-panel`.
- Motion (DESIGN-LANGUAGE "Motion (web app)"), all of it off with reduced motion: a page's sections fade and rise in one
  after another and its header's line draws in; dividers and cut cards' lines draw in; the stats' consistency figures
  count up once (`SbReadout` `countUp`); a chart's line draws with its area and points, bars grow and the heat map fills
  in a wave, each a short step into its section's fade; a layer's scrim fades in while its opaque box grows in (full
  screen: its body enters, and it closes at once), and closing, the box goes at once while the scrim fades out over the
  page; the menu's current mark (in the side menu its fill and line) slides to the item opened (on a resize it moves
  with the items at once); menu items, rows and links draw a hover line (`sb-state-line`), not the current item; the
  focus ring settles onto its control; buttons give a little when pressed; one scan line runs down the content on the
  first load.
- Motion tokens, one source for CSS and TypeScript: `--sb-duration-long`, `--sb-delay-stagger`, `--sb-delay-wave`,
  `--sb-easing-enter`, `-exit`, `-move`; `delayValues`, `easingValues`.
- `scripts/check-styles.ts` fails a motion rule outside `prefers-reduced-motion: no-preference`.
- The end-to-end walk runs with reduced motion; `e2e/motion.spec.ts` runs after it with motion on. It records the motion
  from the browser's events, and checks that nothing is cut off when the stats answer late.
- A page's entrance lasts until the sections that came during it have played theirs (`useSbEntering` with a root).

### Changed

- The media bar shows every trigger button that fits at every width (walk F07; owner 2026-12-29: "should also display
  as icon in the workout bottom row music control"): wide, with labels as far as every shown one keeps its room, the
  bolts first and the workout music one (its own glyph) last, the rest as glyphs (named by their labels and a hover
  title); under 900 px glyphs alone; a phone as many as leave the song 6rem (390 px: one, 430 px: two). Only what
  does not fit goes into ⋯. `layOut` returns `glyphs`; a drawn bar still too wide first turns labels into glyphs.
- A dumbbell exercise's sets read per dumbbell in session detail and its correction editor, as Stats' KG EACH:
  `17.5 kg each × 12`, `WEIGHT (KG EACH)` (walk F14).
- Without a clipboard (plain HTTP) the MCP token's buttons say what they do: SELECT TOKEN, SELECT COMMAND, SELECT
  ADDRESS; the line after the tap on a touch screen says `Selected: touch and hold it, then tap Copy.`, not Ctrl+C
  (walk F15).
- The exercise editor's REST is DEFAULT REST (GLOSSARY "Default rest"), with `New routine rows start with this.
  Routines that already have this exercise keep their own rest.` under it (walk F11; design "Rest timer").

- The rest alarm's line reads what happens when a rest runs out in the present: `Sends to … when a rest runs out.`,
  `Plays on … when a rest runs out.` (was `Sent to`, `Played on`; `Sent to …` is now only the test's answer; UX review
  2026-12-30). The board's lines say the same.

- REFERENCE LIGHT is RELATIVE BRIGHTNESS and REFERENCE MAX is LIGHT'S STRONGEST (owner 2026-12-29); the volume shows
  the Volume level (else the Volume control) and a slide sets the Volume control (owner 2026-12-30).

- The media bar shows on the session page as soon as a routine is open, before its first set too (phone and tablet),
  as the board (owner 2026-12-29). `MediaBarPlace.onSessionPage` is any session page.
- `POST /api/v1/ha/rest-alarm-test`'s body names `entity_ids` (a list) in place of `entity_id`.

- A stepper shows only its number: its unit moved into its label (`WEIGHT (KG)`, `ENTERED (KG)` and `LOADED (KG)` under it, `WEEKLY TARGET (DAYS)`,
  `REMINDER AFTER (DAYS)`, `HEADS-UP (DAYS BEFORE)`), and `SbStepper unit` is read out after the value but not drawn
  (owner 2026-12-27).

- `planDumbbell` builds its sums as the board does since its security review: one layer per plate weight, counts split
  into 1, 2, 4, … parts, no side copied per step, planned up to 500 kg past the handle, only the 32 heaviest plate
  weights (the worst case the record limits allow stays under 1.5 M steps, pinned by a test). Its `handleG` is the
  handle's weight held to 0–100 kg.
- The dumbbell drawing's bare handle: its shaft now ends at the mockup's 112 units, as a loaded one with up to three
  plates does (it reached out to 88, past every plate it could hold), so the shaft's end stands still when the first
  plate goes on.
- DUMBBELL LOAD plans once per weight, handle, plates and dumbbells, not on every render.
- Records read with the board's limits: a plate weight outside 0–100 kg reads as 0 (left out), a plate count is held to
  0–1000, a handle weight outside 0–100 kg makes the handle weight and count 0, a handle count is held to 0–100, and an
  exercise's dumbbells past 10 take the default.

- A phone's routine editor: REORDER's DONE is a plain button; SAVE is the only filled one.
- Wide, a page's header (title, status, actions) stays at the top of the content as it scrolls, as the phone's top bar
  does: an editor's SAVE (routine, exercise, equipment, settings) is always in view.
- A dumbbell's removable weight is called a plate everywhere (WEIGHT PLATES, ADD PLATE). The records keep their wire
  name, `weight_chip`.
- The dashboard is composed as the device's HOME: THIS WEEK is the one big number, LAST SESSION a smaller one beside it,
  the training days across, and NEXT at the foot as one slim bar (the reason on its label line, the routine and its
  variant in accent) that opens the routine. NEXT no longer shows the muscle figures, nor the plain rotation's reason.
  While a session runs on the device (its newest set under 2 h old), the bar reads IN PROGRESS with the session's sets
  and its routine and variant, and turns back to NEXT when the 2 h pass.
- The routine editor's rows are dragged by their drag handle with a finger, a pen or a mouse, on both widths: the row
  lifts and follows, the others make room, the page scrolls near its edge, Escape puts it back. On a phone, REORDER
  shows each row's drag handle in place of move up and move down; the arrow keys on a handle still move its row, and
  each move is read out ("Deadlifts, 2 of 5"). For a screen reader on a phone, REORDER keeps Move up and Move down on
  each row, hidden from sight and out of the Tab order. A lifted row wears the accent's fill inside its line; no accent
  stays on a moved row. Focusing a drag handle no longer selects its exercise. A tap on a handle moves and scrolls
  nothing (a drag starts after 8 px); while a drag runs the arrow keys do nothing and another finger puts the row back.
  During the auto-scroll the lifted row stays under the pointer.

### Fixed

- Stats: the exercise charts end today, as the range line says, so the rest of this week adds no month or year (a
  4W range of 7–30 Dec 2026 no longer ends in 2027), and a month name that would run past the chart's right edge is
  left out, its grid line kept (390 px: no `202`), except the only year label, which then ends at the right edge; a
  range with fewer than two month starts (4W) names its Mondays instead (`7 DEC`, `14`, …, and `2027` for the first
  Monday of a new year) (walk F12). `placeLabels` and `weekTicks` in `SbPointChart/layout.ts`.
- FIRST ACCOUNT checks every field as the server does before sending and says each empty or wrong one at once
  (`Enter a user name`, …), not one per try after the setup token; the rules show under USER NAME and PASSWORD from
  the start (walk F19).
- Session detail: the selected set's fade spans its whole row, HIDE included; its set button keeps the state layer
  (the accent focus ring) but draws no hover tint or line of its own, which would stop at HIDE (walk F20).
- A test reads the board's copy table and checks that SEND TEST, STOP TEST and the rest alarm lines say the board's
  words (walk F16).

- The offline banner no longer moves the session page's controls (UX review of wave A, re-review R2): below the wide
  width it comes inside the room over LOG SET, before the exercise list (over the list in a tall window, under the
  form in a short one, a phone on its side), so neither that room nor the form or LOG SET moves under a finger. On
  every other page, and wide, it stands at the window's foot, a short page (Dashboard) too.
- Wide, the session form is as high as its content and stays under the header, so LOG SET stays in view beside a long
  routine (1280 × 800, twelve exercises).
- The first tap on REPS or WEIGHT −/+ while "Tap anywhere to hear the rest alarm." showed was lost on a phone: the line
  went between the press and the release and the controls moved under the finger. It now keeps its room, unseen,
  until that rest ends (F01).
- Session detail numbers each exercise's visible sets 1, 2, 3 as shown, so two devices' SET 2 merged after both were
  offline read 2 and 3 (F09). Nothing is hidden or deleted.
- After an UNDO of a last set, logging it again moves on to the next exercise with sets left (F10).
- Settings' conflict line names what the other side set: "WEEKLY TARGET (DAYS) is now 7" (F17).
- "Can't reach the server." comes within a moment of the stream ending (was 10–15 s) and goes within 2 s of the
  server's return (was about 15 s): a visible tab asks every 2 s while offline, never while hidden (F18).
- A server whose address can't be reached no longer stacks pulls: no probe starts while one is out, asks made while a
  refresh waits join it (one pull on the return, not a backlog), and the records and stats requests turn offline when
  the reply's headers take more than 8 s (`REPLY_TIMEOUT_MS`, more for a large write), so an editor's SAVE says "Not
  saved: offline" instead of spinning (review I1). A body has no limit while it keeps coming (25 s without a byte is
  offline), and a first sync that fails part way goes on from its last page, so a slow link still finishes (R1). While
  offline, Dashboard and Stats ask the server again only once it answers, and work out the replica's numbers again
  only when it changes (review M7).
- Session detail: HIDE on a set in the middle renumbers no other row (a hidden set keeps its place, unless it was
  undone and logged again) (review M1).
- A typed rest shows what it will be stored as before it is taken ("130 → 2:15"), and "Plain digits are seconds" before
  it is a number: the phone's number pad has no ":". Any typed stepper value the bounds or steps change shows the same
  line (review M2).
- A stepper's button: Enter or Space after a hold the finger slid off steps again (was dropped once), and a stepper
  made unavailable mid-hold stops repeating (review M3, M4).
- Equipment: an offline SAVE with nothing left to save (the value put back meanwhile) no longer leaves "Not saved:
  offline" up (review M5).
- With a worker, the reload question is dropped only once the worker's cache holds the page and its scripts and
  styles, not as soon as the worker is in control (the second load) (review M8).
- The rest's kept tap-line room stays after +1 MIN (review M9).
- Home Assistant screens after the visual review (plan 6e): the media bar measures its trigger buttons as drawn
  (hidden), so SHUFFLE PLAYLIST fits beside the song at 1280 px; More music controls closes on any press outside it,
  the rest of the bar too, and after any trigger runs. A switched-off select shows its value in description (AA),
  only its line and chevron faint. A filterable select's rows have lines, and its popover stays inside the field's
  panel, its border counted. REFERENCE MAX (%) carries its unit; the trigger buttons' LABEL has room for 16
  characters, WORKOUT MUSIC is as wide as its radio; the two-factor hint has the whole row; LOG IN and VERIFY are
  10rem. New lines: an env login refused for its certificate or a bad URL says what to set, and every env fix ends
  with the restart; "Choose what it runs to save it."; REST ALARM ON HOME ASSISTANT says nothing is sent until Home
  Assistant is connected.
- Home Assistant screens after the UX re-check: the media bar keeps the song room for its widest status line ("Home
  Assistant couldn't run it" on one line), a trigger that would leave it less going into ⋯; while Home Assistant is
  away the trigger buttons leave the bar so its notice keeps one line; connecting, it says "Connecting…" over the
  chosen player. A trigger row keeps its controls on one line, "Choose what it runs to save it." under LABEL and RUNS,
  and an empty RUNS says "Choose…" (SbSelect's new `placeholder`). At 390 the login readout is one layout in every
  state, a long URL wrapping in the card. A select's popover opens down whenever two rows fit there, kept over the
  field's scroller (not over the media bar), and no longer flips over its own field's label at 1024.
- Log-out leaves nothing on disk: a send under way goes no further and nothing is cached after it. The log-out
  question says when waiting writes stay only in the tab. An empty server-time header is ignored.
- Session pages after the UX review: HIDE / UNHIDE share a right edge; LOG SET's menu no longer cuts the countdown; the
  offline banner's RETRY and OTHER ROUTINE stay in the content column.
- The session page in a short window (a phone on its side, the offline banner up): the list and the form scroll as one,
  the form first, and LOG SET stays in view, clear of the banner.
- The offline banner keeps its words and RETRY on one row on a phone.
- The session detail page lists the versions of a set corrected more than once from the original on.
- A refused picture upload frees the decoded picture at once.
- A change of an exercise's picture status is announced to screen readers.
- One scroll per page: Stats and the routine editor no longer get a second, outer scrollbar. Visually hidden labels and
  captions far down the content took the page as their containing block and made the document scroll; the scroller
  now contains them, and the shell clips anything past the window.
- At a window just over 900 px (or 600 px), the layout no longer switches back and forth between wide and medium (or
  medium and phone): going up a size takes 16 px past the threshold, so a scrollbar that comes with the wider layout
  cannot flip it.
- At a medium width (600–899 px) the dashboard bar's text starts at the page's edge, as THIS WEEK does, not 8 px
  left of it.
- The dashboard's IN PROGRESS turns back to NEXT 2 h after the session's newest counted set, also when a set the
  device cannot count (its exercise unreadable) was logged after it.
- `SbWidthProvider` keeps its width when its element reports a width of 0 (hidden or not laid out), instead of
  switching to the phone layout.
- On a phone, an exercise's name in a routine and "Unsaved changes" are no longer cut with an ellipsis: `SbPage`'s
  headline wraps, and so does the status in its top bar. A routine with a long name no longer draws "Unsaved changes"
  over SAVE or pushes SAVE off the screen: the back link takes two lines.
- On a phone, the exercise editor's EQUIPMENT and REST no longer take a height of their own, which left a blank gap.
- An exercise the device cannot read (`name`, `primary`, `secondary` or `equipment`) counts no sets, as on the device.
- `SbPage`'s header line no longer shows under the title of every card inside a page.
- The dumbbell drawing's plate labels take two lines where they would run into each other. The Routines card's rows
  meet its lines (`SbCard` `bodyPy="none"`). An exercise's muscle icon in the editor is named by its groups.
- Closing EDIT ROTATION with a changed order asks first, and a hidden rotation record can be written again.
- The pairing countdown also counts the time the computer slept. The stats are asked for again only when the records
  changed, a read failed or the day turned.
- The pairing countdown no longer trusts the browser's clock, and an expired code is dropped. A removal the server
  answered `not_found` for a name it still lists says it failed. User names made only of dots are refused.
- Typing while the routine editor's SAVE is out no longer brings back a routine name (or anything else) another device
  changed, nor drops a change taken back meanwhile.
- The routine editor's SAVE and SAVE ROTATION write only what differs from the stored records, so an unchanged one
  never beats a change still on the device. A wrong edit of an exercise no longer in the routine no longer blocks SAVE.
- A routine's SAVE never writes a blank short name (the first letter instead), and refuses one over 5 characters.
- Logout and a lost session drop the replica's records from memory (`Replica.clear`). The login focuses the field
  that is wrong, says why a first-account form went away, and posts its form.
- `SbStepper` is 136 px at its narrowest, as the web mockups' columns (was 154), takes PageUp and PageDown, and can be
  named by `aria-labelledby`. `useSbWidth` follows the viewport without a provider, and `SbWidthProvider` paints first
  with its own width. The page behind a dialog does not scroll. `SbTable` cells stay on one line. The layer check does
  not read names imported from `foundation/` as components.

### Added

- STEPS, the exercise's how-to (one step per line, up to 600 bytes), on the Exercises page and in the routine
  editor's selected-exercise panel and phone sub-view, after NOTE; saved as `how`. NOTE's placeholder now says it is
  your own reminder.
- Settings → DEVICES (the displays with their sync time, REMOVE, PAIR A DEVICE with the code, its countdown and the
  paired display's name) and ACCOUNTS (change password, ADD USER, REMOVE).
- The Routines list (`/routines`) and the routine editor (`/routines/:id`): the session-ordered table with variants,
  reordering by drag or arrow keys, the exercise picker, the selected exercise's panel, the rotation and its layer,
  DELETE ROUTINE.
- `SbIcon` `drag`: the six-dot handle.
- The routine editor below 900 px: rows that open in place or in a sub-view of one exercise, both variants at once,
  and REORDER mode with move up / move down. Back (browser or phone) closes the sub-view and stays in the editor.
- `SbIcon` `branch`: the Variant row.
- The routine editor's draft (`src/app/pages/routines/routineDraft.ts`): edits, checks and the writes of SAVE,
  DELETE ROUTINE and the rotation.
- The stats page (`src/app/pages/stats`): one range for the page, a card per exercise and its large chart (top set or
  volume, a point's routine and variant).
- The stats page's muscle groups (sets or volume a week), consistency (heat map, fulfilled weeks) and session log with
  HIDE and UNHIDE. Muscle groups and consistency count the device's weeks, and both wrap as the mockup.
- `heatMapWidth(weeks)`: the width at which `SbHeatMap` shows all of them.
- `SbPointChart`: a point's `valueText` and `dayText` replace its value and date as read in the tooltip, name and
  table.
- The Exercises page: the list with search, the editor (wide beside the list, else its own page), NEW and DELETE.
- `SbStepper` `size`: `lg` draws 56 × 48 px buttons.
- `SbStepper` `size`: `xl` draws 56 × 56 px buttons and a 40 px value.
- App graphics (`src/app/graphics`): `MuscleIcon`, `ExercisePicture` with the 15 seed drawings, the
  `--sb-opacity-picture-*` tokens, and the muscle icon of the dashboard's next routine.
- The dashboard (`src/app/pages/DashboardPage.tsx`): this week, the next routine, the last session, the training-days
  map and the year's fulfilled weeks.
- The app's frame (`src/app`): the router, the first account and the login, the shell with its navigation and the
  device status, the phone's MORE page, the banner for an unreached server and the guard for unsaved changes. The
  replica says whether the server answered it (`offline`, `subscribeExchanges`; 5xx counts) and whether it has loaded
  (`loaded`, `loadError`). Until it has, a page that shows records gives way to "Can't load your data." with RETRY.
- The model (`src/model`): the records, the replica of them and its React provider, record ids, kg, local days and
  what counts.
- The rules (`src/model`), with the device's answers: the next-routine suggestion, the dumbbell plan, the dashboard's
  summary and what an edit leaves of a routine's variants.
- The API client (`src/api`), and `npm run test:server`, which runs it against a real `workoutd`.
- The server serves the build, embedded; PWA manifest, icon and service worker; `scripts/check-dist.ts` fails a
  build whose bundle holds a test secret or the showcase, or whose worker is not a classic script.
- `SbPage` `media`, `description` and `bodyPx`; a phone page has 24 px under its content; focus scrolls clear of the
  top bar.
- Layouts: `SbAppShell` (with `SbNavItem`) and `SbPage`; the shell is the app's `sb-shell` container and width
  provider; `foundation/navigation.ts`.
- Charts (composites): `SbHeatMap`, `SbPointChart` (with its pure date axis, `SbPointChart/layout.ts`), `SbBars`;
  their shared parts in `foundation/chart/`; the `--sb-opacity-heat-day`, `-heat-empty`, `-band` and `-area` tokens;
  the chart words in the catalog. `SbGroupKey` is exported by the barrel.
- `SbPointChart` `interactive`, `tooltipHidden` and `detail`, the area at both sizes, the weekday in its tooltip;
  `SbBars` item `label`; `SbHeatMap` `onShownWeeksChange`.
- `SbListRow` `truncate` and `size`, `SbReadout` `descriptionTone`. A list row draws a line above the first of its
  list and shows its tag as plain text; its `onClick` gets the click event. A field's control keeps the caller's
  `aria-describedby` and `aria-invalid`.
- Composites: `SbStepper`, `SbSegmented`, `SbLayer`, `SbConfirm`, `SbTable` (with `SbTableColumn`);
  `SbWidthProvider` and `useSbWidth`; `foundation/useModalDialog.ts`.
- Shells: `SbCard`, `SbListRow`, `SbField` (with `SbOptionItem`), `SbReadout`, `SbActionGroup`; the `sb-shell`
  container name.
- Elements: `SbButton`, `SbIconButton`, `SbChip`, `SbRadio`, `SbBadge`; the shared state layer
  (`foundation/stateLayer.css`), the `--sb-opacity-hover` token and the text tone `inherit`. `SbIconButton` draws a
  16 px on-surface icon (`tone`, `iconSize`); the neutral `SbBadge` border is the disabled grey.
- Primitives: `SbBox`, `SbSurface` (internal), `SbScroll`, `SbText`, `SbHeading`, `SbIcon`, `SbDivider`, their
  examples and READMEs, `docs/components.md`. The examples test now fails a component without examples or one missing
  from the barrel.
- Framework foundation: shared types, padding, margin, layout and dimension mixins, `SbProvider` (theme and built-in
  text), the English catalog, the barrel, the development showcase at `/__showcase`, `docs/props.md`, the
  `--sb-width-page` and `--sb-width-layer` tokens. The app renders under the provider, so it follows the light
  preference.
- Design tokens (framework phase 1): colours for both themes, muscle group colours, text, space, type, gradient and
  duration tokens generated from `src/ds/tokens/source.ts`; the Tailwind mapping (`theme.css`); the Saira font;
  `docs/tokens.md`.
- Web scaffold: Vite, React, TypeScript, Tailwind 4, Vitest, ESLint (copy-table rule on `src/app`).
- Framework phase 0: architecture index, vocabulary registry, anti-patterns.
- Layer check (no import up a layer, no cycle inside one) and style check (no raw colours, no scrolling outside
  `SbScroll`), both run with the tests.
- `docs/features/web-app.md` (repo root): the web app's pages, data flow, and how to run and test it.
