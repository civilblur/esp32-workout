# Web app

The web page of `workoutd`: the full interface for editing and graphs, where the device is the simplified one
(GLOSSARY "Web app"). React + TypeScript in `server/web`, built by Vite and embedded in the server binary, so the one
Docker container serves it on port 8787. Mockups: `docs/mockups/project/Web*.dc.html`, widths in
`docs/mockups/RESPONSIVE.md`: wide from 900 px (side menu), medium 600–899, phone below 600 (tab bar).

## Pages

| Page | Address | What it does |
| --- | --- | --- |
| Log in, First account | any, before the app | While no account exists, the first account is made here; it asks for the SETUP TOKEN, which is in the server's log at start (`server/README.md`, "First account"). Otherwise LOG IN |
| Dashboard | `/` | This week against the weekly target, the last session, the training-days map and the year's fulfilled weeks, then the next routine (below) |
| Session | `/session`, `?routine=<id>&variant=<n>` | Logging sets, with the rest timer and its alarm (`web-session.md`) |
| Stats | `/stats`, `?range=4w`, `6m`, `1y`, `all` (12W without one) | A card per exercise that opens a large chart (TOP SET or VOLUME); muscle groups per week (Sets or Volume); consistency; the session log with HIDE and UNHIDE |
| Session detail | `/sessions/:id` | One logged session, from a date in the session log: correct, HIDE and UNHIDE its sets, or the whole session (`web-session.md`) |
| Routines | `/routines`, `/routines/:id` (`new`) | The list, and the editor: name, short name, type, the exercises in session order with sets, reps and rest, variants, reordering (below), the selected exercise's panel, EDIT ROTATION, DELETE ROUTINE |
| Exercises | `/exercises`, `/exercises/:id` (`new`) | The list with search, and the editor: name, muscle groups, equipment and handle, rest, note, steps (the how-to, one step per line, up to 600 bytes, a live count under it; characters the board's font cannot draw, such as emoji or CJK, are named there and left out on the board, without blocking SAVE), the picture; DELETE EXERCISE |
| Equipment | `/equipment` | Weight plates and handles, and LOAD A DUMBBELL, which draws one dumbbell from what is typed |
| Settings | `/settings` | TRAINING (weekly target, reminder after, heads-up, REST ALARM), DEVICES (remove, PAIR A DEVICE), ACCOUNTS (change password, ADD USER, REMOVE) |
| MORE | `/more` | Below 900 px: the way to Equipment and Settings, the device status and LOG OUT |

## Dashboard

One composed page, as the device's HOME (DESIGN-LANGUAGE "Home screen"; mockups `WebDashboard.dc.html` and
`WebDashboardPhone.dc.html`): THIS WEEK is the one big number (72 px, accent, the target `/ 2` beside it, the days
still to go under it), LAST SESSION beside it in a smaller figure with the routine and variant done, TRAINING DAYS
across the page with the year's fulfilled weeks, and NEXT at the foot as one slim split bar (GLOSSARY): a line over
it, the label with the reason at that line's end (none for the plain rotation: NEXT says it already), over the
routine and its variant in accent. No muscle figures and no button words. The bar's main part opens the session page
for that routine and variant, so it has no forward chevron; after a divider a chevron part opens OTHER ROUTINE (not
there without another startable routine). A reason too long for the label line goes under NEXT rather than being cut.
The bar's text lines up with the page's edge; its line is as wide as the header's (the page's when wide, the screen's
below 900 px, where the top bar's line spans the screen too), and on a wide window only its hover runs past the page's
edge. On a phone THIS WEEK's line wraps under the number so LAST SESSION keeps its room.

While a session runs (GLOSSARY "Running session": its newest counted set is less than the settings' session gap old,
2 h by default), the bar reads IN PROGRESS as on the device: the session's sets at the label line's end ("3 sets
logged"), over its routine and variant, with "Back to session". It opens `/session` and has no chevron part. It is
worked out from the records and the waiting writes and goes back to NEXT when the gap passes, without a refresh. A
session with nothing to show takes no tap. The session pill shows on every page meanwhile (`web-session.md`).

## Reordering a routine

A row of the routine editor moves by its drag handle (GLOSSARY): at each row's start on a wide page, at each row's end
in REORDER mode on a phone (DONE leaves it; SAVE stays the one filled button). It is dragged with a mouse, a finger or a
pen: the row lifts and follows, the others make room, the page scrolls near its top or bottom edge, and letting go drops
it. Only past 8 px does it scroll or drop, so a tap moves nothing. Escape, a cancelled touch or a second finger puts it
back. Only the handle holds the touch, so the page still scrolls from anywhere else. Arrow up and arrow down on a
focused handle move its row one place; on a phone, REORDER also has Move up and Move down on each row for a screen
reader, hidden from sight and out of the Tab order. Each move is read out ("Deadlifts, 2 of 5"). A row moves only within
its own list: the main list, where the variant block is one row, or its variant. The change is part of the draft until
SAVE.

## Data flow

- **Records.** Each tab keeps a **replica** (GLOSSARY "Replica") that pages read, pulled with `GET /api/v1/changes` in
  pages of 500: after login, then what changed when the changes stream (below) names it, when the tab becomes visible
  again and every 60 s (15 s while the session page is shown and the stream is down or behind, below). It is cached in
  IndexedDB (GLOSSARY "Replica cache"), so the app shows its records at once. A database with a new `db_id` (a restored
  backup) is pulled again from the start.
- **Edits** of exercises, routines, equipment and settings go to the server first (`POST /api/v1/records`,
  `protocol/README.md` "Web writes"), and the replica takes the stored versions. The device gets them with its next
  pull.
- **Sets and sessions** go through the **web outbox** (`web-session.md`): stored in this browser, shown over the
  replica, and sent until the server confirms them.
- **Stats** and the training days come from the server's stats routes, with the browser's local date as `today`. The
  Stats page asks one series per exercise with sessions in the range, and asks again after each exchange of the
  replica.
- **Devices, accounts and pairing codes** are read from and written to their own routes, not records.

## Changes stream

While logged in, the app holds one WebSocket to `GET /api/v1/stream?live=1` (`src/api/stream.ts`, the browser sends
the session cookie). Each `live` message (GLOSSARY "Live session state") is kept by `ReplicaProvider`, and
`useShownLiveState()` gives the shown live state (GLOSSARY): the server's decision with this browser's own writes on
top while the stream is open, the page's own (`liveStateOf`) otherwise. Every tab keeps the newest `change_no` a write
was confirmed at in the store's `meta` (in the same transaction as the write leaves the outbox; another database starts
over), so a write one tab sent for another is never shown as gone before a `live` message covers it. A `changes` message with a number above the replica's cursor runs the replica's pull, one at a time.
A dropped or refused connection is tried again after 1, 2, 4, 8, 16, then 30 s; logging out closes it. A close 4401
(the session is over) refreshes the replica once, so the API's 401 leads to LOG IN, and stops. A connection can die
unheard (a phone that slept or changed network), so the app opens it anew when the tab becomes visible again and on the
browser's `online` event. While the stream is open the 15 s quick refresh of the session page is off; the 60 s and
on-visible refreshes stay. From a failed pull until the next good one the quick refresh runs too: what a message named
may be missing. Behind `npm run dev`, Vite's `/api` proxy passes the upgrade on (`ws: true`) and keeps `Host`, which
the server compares with `Origin`.

## Saving and deleting

- The routine, exercise, equipment and settings editors hold a **draft** until SAVE. Leaving a page with unsaved
  changes asks first. Devices, accounts, EDIT ROTATION and HIDE act at once.
- **Changed elsewhere.** A SAVE over a record that changed since it was read is refused whole. The page keeps the
  draft and says so; SAVE again replaces the other change. In Settings and Equipment a field not typed here takes the
  other writer's value, so the second SAVE replaces only what was typed.
- **Later change wins** between the device and the web (the conflict rule). A device edit of an exercise or routine
  made offline before a web save of the same record is dropped.
- A write keeps the fields the web app does not know, so it never strips what the device or a newer version added.
- DELETE EXERCISE and DELETE ROUTINE ask first and only hide the record. A deleted exercise leaves every routine that
  is not itself deleted; a deleted routine leaves the rotation. Sets and sessions stay.
- **No logged set is replaced.** The server lets a stored `set` change only `hidden`, and a stored `session` only
  `hidden`, `variant` and `rest` (`logged_record`). A set correction is a new set.

## Accounts, devices and other rules a reader meets

- Every account sees the same data. Any account can remove any other; no password is asked again. Devices already
  paired stay paired.
- A login session lasts 30 days. LOG OUT erases this browser's copy of the records; writes still waiting stay
  (`web-session.md`).
- **MCP tokens** (Settings → MCP TOKENS, `docs/features/mcp.md`): any account makes, sees and removes them, each with
  who made it and when it was last used; a token is shown once, with the ready `claude mcp add` command. A password
  change removes the account's tokens, and a removed account's tokens go with it. At most 20, no name twice.
- A pairing code lasts 10 minutes and is good only while the web session that asked for it is. The layer counts it
  down and shows the name of the display that paired.
- The **rest alarm** (Off, Chime, Pulse, Bell, Triple beep) is kept in the `settings` record and made with Web Audio;
  here it is picked and played.
- The theme follows the system's dark or light preference; there is no switch.
- Every word on a screen is in `server/web/src/app/copy.ts`, or `server/web/src/ds/locales/en.ts` for the design
  system's own.

## Offline and installing

The app has a manifest and a service worker (`/sw.js`), which is registered only in a secure context: HTTPS (such as
`tailscale serve`) or `localhost`, not plain HTTP to a LAN address. The worker keeps the app's own files, never
`/api/`. The records are in the replica cache and the sets logged meanwhile in the web outbox, so over HTTPS the app
opens without the server, shows its data and logs, until the login session ends. Over plain HTTP the page needs the
server to load; what waits stays in the browser.

## Motion

Calm machine precision (DESIGN-LANGUAGE "Motion (web app)"): a page's sections come in one after another, lines draw in,
the stats' consistency figures count up once, charts draw and the heat map fills in a wave, menus mark the item opened
with a sliding marker, and a layer's scrim fades in and out. Each motion plays once when its part appears; nothing loops
or moves the layout, and with reduced motion nothing moves. How: `server/web/docs/motion.md`.

## Home Assistant

Pickers, media controls and trigger buttons: `web-home-assistant.md`.

## Run and test

`docs/DEVELOPMENT.md`, "Web app". The design system and its rules: `server/web/docs/README.md`. Plan and rulings:
`docs/superpowers/plans/2026-12-25-web-app.md`; logging on the web:
`docs/superpowers/plans/2026-12-25-web-session.md`.
