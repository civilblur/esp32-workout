# Glossary

One meaning per term. Use these in docs, code and conversation; add a term here before using it anywhere else.
"Owner's word" records what the owner calls something when it differs from the term.

## Training

| Term | Meaning | Not to be confused with |
| --- | --- | --- |
| Exercise | One movement you define: name, muscle groups, equipment, and default weight, sets and reps (bench press, front squat). Owner's word: "workout" (as in "define workouts"). The code says `exercise` so it never clashes with "worked out" meaning a session. | Session |
| Muscle group | A body area an exercise trains (chest, back, shoulders, biceps, triceps, forearms, abs/core, quads, hamstrings, glutes, calves, traps). An exercise has one primary group and any number of secondary ones. | |
| SIBYL SYSTEM OS | The app's internal name (owner), shown on the boot heading and in Settings → ABOUT with its version `V1.2.3`, bumped by every flash as NERV OS does (OWNER-NOTES). | |
| Boot version | The boot heading's `VX.Y.Z`, bumped by every flash (slices changed: X; source files: Y; else Z) by `tools/boot_version.py`, copied from esp32-music-display. | |
| Exercise note | The owner's own short reminder on an exercise ("seat at 4"), up to 160 bytes, shown NOTE in the how-to layer. Not how the movement is done: that is the exercise how-to. | Exercise how-to |
| Exercise how-to | How to do an exercise, in short numbered steps (setup, the movement, the key cues, one common mistake): `how` in the `exercise` record, plain text up to 600 bytes, one step per line. The seeded exercises come with one; it is edited in the web app (Exercises page, routine editor) and read on the board. Wherever the field is labelled it is **STEPS** (board and web; the web says "Steps: too long, 600 bytes at most"); "How to" names only the how-to layer and the controls that open it. Shown after the note, never before it. | Exercise note |
| Exercise picture | The movement drawn as a pictogram: start pose faint, end pose solid, the weight in the accent; or an uploaded picture (web app). | Muscle icon |
| Uploaded picture | An exercise picture uploaded in the web app: a JPEG of at most 480 × 496 px and 256 KiB that the browser makes from the chosen image (a centred square), stored by the server in its database under its picture id and named by the exercise record's `picture_upload`. The web app shows it instead of the built-in picture; the device keeps its built-in picture or muscle icon until a firmware plan fetches it. | Exercise picture |
| Picture id | The first 32 hex characters of the SHA-256 of an uploaded picture's bytes: the same bytes always get the same id. | Record |
| Top set | The heaviest set of an exercise in one session, with its reps (60 kg × 8). Stats plot one top set per session. | Carried weight |
| Sets per muscle group | Stats measure for muscle groups: logged sets per week where the group is the primary one ("MAIN" on screen); sets where it is secondary show lighter ("HELPING") and are not counted. | Volume |
| Stats | The device tab and web page with graphs (was "History" in early mockups). Range: 4W, 12W, 1Y, ALL (web also 6M). | Session log |
| Synergistic pair | Muscle groups that work together and are trained together: chest + triceps (push), back + biceps (pull). From the owner's notes. | Antagonistic pair |
| Antagonistic pair | Muscle groups with opposing actions, trained together so one recovers while the other works: chest + back (push vs pull), biceps + triceps (flexion vs extension). From the owner's notes. | Synergistic pair |
| Routine | A named collection of exercises in an order, each with its target weight, sets and reps. Not tied to a day. Has a routine type. | Rotation, Session |
| Routine type | A category for routines: full body, push, pull, legs, upper, lower, or one the user adds. | Muscle group |
| Variant | A rotating block of extra exercises inside a routine (the owner's A1 / A2): a routine with variants uses the next one each time it is done. | Routine |
| Variant block | The place in a routine's list where the chosen variant's exercises go; the device shows it as one row "Variant". | Variant |
| Rotation | An optional order of routines (A → B → A …) the suggestion follows first. | Routine |
| Exercise editor | The page of one exercise in a routine, opened from the routine editor: sets, reps and rest of this routine, and the exercise's own name, equipment, handle, muscle groups and note, which change in every routine, and a How to row (the how-to icon, the steps' count or None) that opens the how-to layer; the steps are not edited on the board. It edits the routine's draft. | Routine |
| Default handle | What an exercise's Handle row says while it names no handle of its own: it follows whichever handle is the default. | Handle |
| Draft | An editor's unsaved copy of a routine and the exercises it changed; written on SAVE only. | Record |
| Session | One time you did a routine (or a free set of exercises): when it started, which routine and variant, and the sets you logged. The first logged set starts it and 2 h without a logged set ends it; there is no start or finish button. "Haven't worked out in X days" counts days since the last session. | Exercise |
| Set | One logged set within a session: exercise, weight, reps, and when. | |
| Counted | A set or session that stats, days and rules see: a session counts when it is not deleted, or a set of it changed after the delete; a set counts when it is not deleted, its session counts and its exercise has a record the device can read: a `name`, a known `primary` group and `equipment`, and no unknown group in `secondary` (a deleted exercise still has its record). Only such a set brings a deleted session back. | Set, Session |
| Running session | The session of the newest counted set while that set is less than 2 h old; the next set of the same routine joins it. | Session |
| Record time | The time a record gets: the clock's when it is set, else an approximate one (the newest time known at the start plus uptime). | Session |
| Carried weight | The weight an exercise starts at: what you last logged for it, in any routine. The exercise's own weight is used only before its first session. | |
| Volume | Weight × reps summed; a dumbbell exercise counts every dumbbell (8 kg × 10 with two dumbbells = 160 kg). | |
| Range | The period a stats view covers: 4W, 12W, 1Y, ALL on the device (the web app also 6M); weeks start Monday and end with the current week. | Routine |
| New best | A session whose top set is heavier than every earlier session's top set of that exercise; the first session is not one. | |
| Exercise view, Muscles view | The two views of the STATS tab, picked by its EXERCISE \| MUSCLES switch. | Stats |
| Point chart | The device's graph of one exercise: a point per session (per month past 100 sessions) placed by its date, a line through them, a new best filled in the accent. | Graph points |
| Group bar | A muscle group's bar in the muscles view: last week's main sets, then its helping sets, and a mark at the range's average. | Sets per muscle group |
| Bucket | How a per-exercise series groups its points: per session, or per calendar month past 100 points. | Batch |
| Rest timer | The countdown that starts by itself when a set is logged; its length is set per exercise. | |
| Rest alarm | The sound for the end of a rest (Off, Chime, Pulse, Bell, Triple beep), kept in the `settings` record as `rest_alarm`. Picked and played in Settings; the session page plays it once when a rest runs out, scheduled on the page's audio clock when the rest starts, once a tap on the page has turned sound on (plan 5b). The device has no speaker: at the end of a rest its readout counts up. | Rest timer |
| Heat map | The home screen when not training: one dot per day, lit if you trained that day, columns of weeks; a week with the target's number of lit dots is fulfilled. Binary, no shades. | Graph |
| Fulfilled week | A week with at least as many training days as the weekly target. | |
| Trigger button | A button that runs a Home Assistant script, scene, automation or button you pick (from esp32-music-display). | |
| Workout music | The trigger button tied to your Home Assistant script for the Plex workout playlist. | Media player |
| Suggestion | The routine (and variant) the device proposes next, with a one-line reason (none for the plain rotation: NEXT says it). | Reminder |
| Rested | A muscle group not trained as a main group for 48 hours or more (or never). Without a rotation, the routine with the most rested groups is suggested. | |
| Core due | Fewer than 2 sessions this week had a set with abs/core as its main group. | |
| Wi-Fi page | Settings → Wi-Fi: the joined network (tap: forget it), the other saved networks (tap: join) and JOIN ANOTHER NETWORK, which opens the setup's network list with a back. | Setup |
| Server page | Settings → Server: the address, the sync state, PAIR or UNPAIR. | Wi-Fi page |
| Home Assistant page | Settings → Home Assistant: logged out, the login form (URL with FIND, user name, password, LOG IN; then the two-factor code when Home Assistant asks); logged in, the URL, the user name, the Home Assistant status and LOG OUT. | Server page |
| Joined network | The network the device is connected to now. | Saved network |
| Saved network | A network that joined before and whose password the device keeps; it joins one by itself. FORGET removes it. | Joined network |
| Weekly target | How many training days a week you aim for (default 2; adjustable). Owner's words: "2 full body workouts a week", then "two lighted dots for each week". | |
| Training day | A day (local midnight to midnight) on which a session with at least one logged set **started** (a session past midnight counts for its start day), of any routine. What the heat map, the weekly target and the reminder count. | Session |
| Training settings | The weekly target, remind after, heads-up and session gap. They are records, so the web app edits them too. | Settings (the tab) |
| Training store | The device's in-memory view of the journal: the newest version of every record, by kind. Every change goes through the journal first. | Session |
| Theme | DARK or LIGHT, a device setting kept in NVS; the web app has its own. | |
| Reminder | The notice that it has been X days since the last session. | Heads-up |
| Heads-up | The earlier notice that the reminder day is near (default 1 day before X). | Reminder |
| Weight plate | One removable plate for a dumbbell handle (owner's word), defined by you: its weight and how many you own. Its record type and data keys on the wire, and in the server's database, keep the older name `weight_chip` (`protocol/README.md`), so devices and records from before keep syncing; `chip` otherwise means the ESP32 silicon or a UI chip. | |
| Handle | The dumbbell bar the plates slide onto, defined by you like the plates: name, weight, how many you own; one is the default. Its weight counts in the exercise weight. | |
| Dumbbell view | The drawing, on tap of a dumbbell exercise's weight, of one dumbbell with the weight plates to load on each side. The weight is per dumbbell. Titled DUMBBELL LOAD on screen; it also offers the other load the owned plates make (USE). | |
| How-to layer | The look layer behind the session screen's how-to button and the exercise editor's How to row, headed HOW TO · the exercise's name (two lines before a long name is cut): the exercise's picture with its note beside it (NOTE), then its how-to (STEPS) at full width, a step a line, its typed number hanging left of its wrapped lines; without a note, STEPS stands beside the picture. The body scrolls, a 2 px thumb at its right. | Exercise how-to |
| Session screen | The screen for logging sets: the session's exercise list with one shared form beside it, for the selected exercise. | Session |
| Session page | The web app's session screen (`/session`; a routine not started yet: `/session?routine=<id>&variant=<n>`): the session's exercise list with one shared form, beside it on a wide page, under it on a phone. Opened from the dashboard's split bar, OTHER ROUTINE or the session pill; like the device it starts nothing until the first LOG SET. Not the login cookie ("Web session"). | Web session |
| OTHER ROUTINE | The quick-choice layer the split bar's chevron part opens (device and web): the other startable routines, each with its next variant, never the bar's own; a row opens that routine's session screen or page. | Rotation |
| Session detail | The web page of one logged session (`/sessions/<id>`), opened from Stats → SESSIONS: its sets by exercise, where a set is corrected, hidden or shown again, and the session hidden or shown. | Session page |
| Set correction | A web fix of one logged set's weight or reps: the old set is hidden and a new set takes its place (same session, exercise, set number and time; `corrects` names the old one), so nothing is overwritten. Removing a set is HIDE, undone by UNHIDE. The device only undoes the last set (UNDO SET). | Hidden flag |
| Screen wake lock | The browser's hold that keeps the screen on while the session page is shown (Screen Wake Lock API). Browsers grant it only over HTTPS or on `localhost`, so away from home the app is opened through `tailscale serve`. | Screen timeout |
| Media bar | The 56 px strip at the foot of the session screen, a line over it, with the music controls: previous, play/pause (ringed by the track position), next, and the song; then the WORKOUT MUSIC button when a trigger button is the workout music. | Status bar |
| Play ring | The round play/pause button, ringed by the track position: ticks round a 76 px disc on MUSIC, a plain ring in the media bar. | Media bar |
| Volume bar | MUSIC's row of 24 rising segments, lit up to the volume; a tap or a drag sets it. | Level bars |
| Session pill | The status bar's `● ROUTINE B · B1`, shown on every tab while a session runs; a tap goes back to it. In the web app: the side menu's first item on a wide page, the top bar's end below 900 px (the session page's own phone header shows it with the variant). | Status word |
| Code boxes | The row of one box per digit that shows a code being typed (the pairing code): filled, the caret box (where the next digit goes), empty, or all marked wrong. | Text field |
| Number pad | The on-screen digit keys (1–9, then 0 and delete) under the code boxes or the code field. The empty cell left of the 0 can hold an action key (VERIFY on the Home Assistant page's two-factor step). | Keyboard |
| Layer | A box over the screen, one of three kinds (DESIGN-LANGUAGE "Close or back"): a look or quick choice (a frame with × as its only exit), an edit page (a full page with ‹ BACK and a button that says its effect), a confirm box (CANCEL and the named action). | Menu |
| Toggle | An outlined button that stays on or off, several of a group at once (the exercise editor's secondary groups). | Switch row |
| Drag handle | The grip (six dots) at the right end of a row in the routine editor's REORDER mode. A press on it lifts the row at once (a long press anywhere on the row too): the lifted row follows the finger, the others slide to open the gap where it would land, the list scrolls by itself near the page's top or bottom edge, and the release drops it there. Each row moves within its own list (the main list with the variant block, or its variant). | Handle |
| Split button | A button in two parts: the main action, and a chevron that opens a menu of the rarer actions for the same thing. | |
| Split bar | HOME's full-width foot bar, a line over it: the main part shows the suggestion (NEXT, the routine, its variant) or the running session (IN PROGRESS) and opens it; after a divider a narrow chevron part opens OTHER ROUTINE. The split button's pattern as a bar. The web dashboard's bar is the same, chevron part included (plan 5b). | Split button |
| Web app | The server's web page: the full interface for editing and graphs. The device is the simplified one. | Server |
| Side menu | The web app's 220 px navigation on wide pages from 1280 px, with the device status and the account at its foot. From 900 to 1279 px it is the menu rail. | Menu rail, Tab bar |
| Menu rail | The side menu folded to 96 px, each item its icon over its 12 px label (the side menu's own words), from 900 to 1279 px (a tablet): the current item marked, each icon named for a screen reader. Its MENU button opens the whole side menu, the device status and the account included, as a layer from the left. | Side menu |
| Editor panel | A list's editor as a layer from the right over the list (scrim, × closes, Escape), wherever the list and its editor do not fit side by side: the exercise editor beside the exercises, the selected exercise beside a routine's rows. It keeps its SAVE in its foot. Back closes it: the exercise's address, or for a routine's exercise an entry of the page's history. | Layer |
| Tab bar | The web app's five bottom tabs below 900 px (HOME, STATS, ROUTINES, EXERCISES, MORE). | Side menu |
| MORE page | The phone's list of EQUIPMENT, SETTINGS and LOG OUT under the device status. | Settings (the tab) |
| Drag handle (web) | The device's Drag handle, in the web app: the dotted grip on a row of the routine editor (wide: at each row's start; phone: at the end of each row in REORDER mode). Held and dragged with a mouse, a finger or a pen, it moves the row to another place of its own list; the arrow keys on it move the row one place. Read out as "Move …". | Handle |
| Replica | The web app's in-memory copy of every record, pulled with `/changes` and kept in the replica cache; pages read it with the web outbox's pending writes over it. Edits of exercises, routines, equipment and settings go to the server first; sets and sessions go through the web outbox. | Training store |
| Graph points | The numbers behind a graph, computed by the server; the device draws them. | |

## Data and sync

| Term | Meaning | Not to be confused with |
| --- | --- | --- |
| Journal | The device's durable record store on its flash: every exercise, routine, session and set, as records with ids. | Event log |
| Seed data | The owner's exercises, Routines A and B, the rotation, the settings, the default dumbbell handle and the two weight plates, with fixed ids in `protocol/seed.json`, applied by the server on every start (an edit or hide wins) and by the device on its first start; editable like any record. | |
| Account | A web app login: user name and password; all accounts see the same data. | Device |
| Pairing code | The 6 digits the web app shows for 10 minutes; typed on the device, traded once for a device token. It dies with the web session that asked for it. | |
| Device token | The device's secret for the sync API; the server keeps only its hash; revoked from the web app. | |
| Web session | The 30-day login cookie `sibyl_session`. | |
| Record | One entry in the journal: an id (128 bits; the device's ids are its writer id's first 8 bytes and a counter, not random per record), a kind, its data, its change time (maybe flagged approximate), its writer id and its journal sequence number. The later change time wins. | |
| Outbox | The journal's records the server hasn't confirmed yet (sequence number above the acknowledged one). Never deleted; only acknowledged months may be dropped when the journal fills. | |
| Sync | One exchange with the server: the device sends its outbox, the server stores it and confirms up to a sequence number. | |
| Sync cycle | One run of sync on the device: the outbox pushed in batches, then the server's changes pulled page by page; one at a time, at link up, 1 s after the device writes its own records, every 30 s while records wait and every 15 min. | Sync |
| Server | The Docker container on the home network that stores everything and serves the graphs page. | Home Assistant |
| Writer id | The 128-bit id of one journal or of the server: a journal's is random, made when the journal is created, and its first 8 bytes start every record id it makes. In a change-time tie, the higher writer id wins. | Device id |
| Sequence number | A writer's own counter, one per record version it writes; it only goes up. | Server change number |
| Torn tail | The bytes after a journal file's last complete line, left by a power cut; never shown as saved, cut at the next start. | |
| Seed record | A record of `protocol/seed.json`: a fixed id, writer 32 zeros and `changed_at_ms` its seed revision, never written to the journal; any real version beats it. | |
| Seed revision | A seed record's `changed_at_ms`: 0 at first, raised by one when the seed record changes, so the new seed version beats the older one everywhere and still loses to any real edit or hide. | Server change number |
| Acknowledged sequence number | `acked_seq`: the highest sequence number the server has handled. | |
| Batch | The records one `POST /api/v1/sync` carries, at most 100, stored all or nothing. | |
| Server change number | `change_no`: the server's counter, bumped when a stored record really changes; what a pull asks "since". | Sequence number |
| Database id | `db_id`: the random id of a server's database, made new whenever the server opens a restored backup copy; a device that meets another one sends its journal again and pulls from 0. | Writer id |
| Pull cursor | The server change number a device has pulled up to, `since` in `meta.json`. | Sequence number |
| Pulled record | A record the server sent in a pull, stored in the journal with its writer's id and no sequence number (`AppendKind::pulled`); never pushed back. | |
| Web write | A record version the web app sends with `POST /api/v1/records`; the server gives it its own writer id and a time later than the stored one. | Pulled record |
| Logged record | A stored `set` or `session` as a web write sees it: a set may change only its `hidden`, a session only its `hidden`, `variant` and `rest`; anything else is refused (`logged_record`). A set correction is a new set, not a change. | Pulled record |
| Sync marks | `meta.json`'s acknowledged sequence number, pull cursor and database id, written together. | |
| Server address | The server's host and port as typed on the device; plain HTTP. | |
| Refused record | An own record the server refuses with `invalid_record` at the batch's first place: the device skips it (its acknowledged sequence number moves past it), keeps it in the journal and counts it on the Server page. | |
| Hidden flag | A record's delete: the record is kept, hidden from lists, and decided by change time like any edit. | |
| Event log | The device's own diagnostic log in its log partition (as in the sibling projects). Not training data. | Journal |
| Changes channel | The one open WebSocket from the server to each client (`/api/v1/stream`), which only says "changes up to N exist" and the server's time; the client then runs its normal pull. When it is down, the scheduled sync cycle carries on. | Sync cycle |
| Server time | The server's clock, sent as `X-Server-Time-Ms` on every reply and in every changes channel message. The device sets its clock from it first (then SNTP, then Home Assistant's `Date` header); the web app counts against it through its server clock offset. | Record time |
| Server clock offset | The web app's estimate of server time minus its own clock, from the replies' `X-Server-Time-Ms` and their round trips. | |
| Web outbox | The web app's writes of sets and sessions the server hasn't confirmed, kept in the browser's IndexedDB (store `outbox`) before the page shows them; sent at once, again until the server confirms each, and never dropped otherwise (one the server refuses becomes a refused write). It survives a reload, a closed tab and LOG OUT. | Outbox |
| Pending write | One entry of the web outbox: a record id and kind, the data keys it sets (its patch) and perhaps `hidden`. At each send its data is the held record's with the patch over it and its base the held `change_no`, so a changed record is written over, not refused. The replica's snapshot shows it over the held version. | Web write |
| Refused write | A pending write the server refused for good (422): moved out of the web outbox into the browser's `refused` store, kept and counted, never sent again by itself. | Refused record |
| Repeated write | A web write whose kind, `hidden` and `data` equal the stored version's: the server answers with the stored version and writes nothing, whatever its base, so a pending write sent again after a lost reply is confirmed, not refused. | Web write |
| Replica cache | The replica's records, cursor, database id and last server clock offset, kept in the browser's IndexedDB (store `records`, `meta`), so the app opens with its data when the server can't be reached. Erased at LOG OUT; the web outbox stays. | Replica |
| Rest end | When the running rest runs out: the last set's time plus its rest, or the session record's `rest.ends_at_ms` once `+1 MIN` moved it. Synced with the session, so the device and the web app show one countdown. | Rest timer |

## Screen and Home Assistant

| Term | Meaning | Not to be confused with |
| --- | --- | --- |
| Home Assistant | The owner's home automation server. Written out in full on screens. | Server |
| Media player | A Home Assistant `media_player` entity the music controls drive. | |
| Reference light | The light or light group entity the screen brightness follows. | |
| Reference max | The light brightness (e.g. 70 %) treated as "full": at or above it, the screen is at its full brightness. | Screen brightness |
| Light follow | The setting that makes the screen brightness follow the reference light (esp32-music-display's RELATIVE BRIGHTNESS, same rule). On while a reference light is chosen and Home Assistant is logged in (logged out stops it; the choice is kept). Its page: Settings → SCREEN → `Brightness` → `Light follow` (REFERENCE LIGHT, REFERENCE MAX, SCREEN FLOOR, SCREEN CEILING, *Screen off when the light is off*, the chart and the readout). While it is on the SCREEN row reads **Follows light**. | Auto-dim |
| Light follow readout | The light follow page's live line `LIGHT 35 % → SCREEN 60 %`: the light's level now and the screen's level it gives (without auto-dim); `Off`, `On` (a light that can only be on or off) or `–` (no level yet) in place of a number. While Home Assistant or the light is away it shows the last values dimmed. | Level preview |
| Screen timeout | How long the screen stays lit without a touch: Settings → SCREEN → `Screen off after` (30 s, 60 s, 5 min, 10 min, 60 min, 120 min, Never; default Never, the screen always on; "Always on" did not fit the stepper, sim 2026-12-25). With a presence sensor (plan 6b) it counts from the later of the room going vacant and the last touch, never while someone is (esp32-music-display's "one timeout"); a vacant room always turns the screen off, also while kept on and with Never (then 30 s after; owner 2026-12-26). While presence is unknown it counts from the last touch, or from when presence became unknown while the screen was lit. | Sleep schedule |
| Sleep schedule | The hours the screen stays off: Settings → SCREEN → `Sleep` (on or off, OFF FROM, TO; may cross midnight; default off, 23:00–07:00). A tap lights it for the wake window. While the clock is not set, the screen counts as on. | Screen timeout |
| Sleep hours | The sleep schedule's off hours, now: the schedule on, the clock set and the minute inside them. | Night |
| Auto-dim | The screen's fade to a lower level after a time without a touch, before the timeout turns it off: Settings → SCREEN → `Auto-dim` page with DIM AFTER (Never, 15 s, 30 s, 60 s, 5 min, 10 min; default Never), DIM BY (25 %, 50 %, 75 % of the brightness taken away, or Lowest, 5 %; default Lowest) and SLEEP HOURS ONLY. The level is rounded down to 5 %, never below 5 % and always a step below the brightness. A touch on a dimmed screen undims it and still acts. | Screen timeout |
| Sleep hours only | Auto-dim only in the sleep hours, where the screen is lit by a wake or by presence; outside them it never dims (so with the sleep schedule off, never). | Sleep hours |
| Kept on | The session screen's hold on the screen: while it shows, the sleep hours, the screen timeout and auto-dim don't apply; the screen stays at its level (the brightness, or light follow's). A vacant room still turns it off (presence has priority, owner 2026-12-26). Leaving the screen (‹ HOME) lets go. | Screen wake lock |
| Alert wake | A wake meant to catch the eye: the rest running out, or a new reminder or heads-up banner outside the sleep hours. The screen shows the brightness, never dimmed, until a touch or 30 s. | Wake window |
| Wake overlay | The black layer over the whole screen while the backlight is off: it takes the first touch, which only wakes the screen and presses nothing under it. | Layer |
| Level preview | While a brightness slider moves the screen shows the slider's level; the level is stored on release (the preview ends 2 s after the last touch should the release get lost). | Brightness |
| Backlight curve | How a level (the brightness, auto-dim, each step of a fade) becomes the LED's power, as the eye sees light: power = 5 + 95 × ((level − 5) / 95)^2.2 above 5 %; 0, 5 and 100 % keep theirs (esp32-music-display, owner 2026-12-25). | Brightness |
| Presence | Whether someone is in the room, from a Home Assistant presence sensor (plan 6b): occupied, vacant or unknown. Only a real `off` counts as vacant. Unknown: no sensor, none reported yet, the sensor `unavailable` or `unknown`, Home Assistant not connected, or the quiet window after it connects until the sensor's state comes; the screen then works as without a sensor (no last state is kept). Vacant has priority over the other screen rules (owner 2026-12-26). | Arrival |
| Home Assistant session | What the device keeps of its Home Assistant login, in NVS namespace `home_assistant`: the URL and user name (key `login`) and the access token, refresh token and expiry (key `tokens`). Never the password. Only Home Assistant's own refusal of the refresh token (`invalid_grant`, `access_denied`) ends it. | Web Home Assistant login |
| Web Home Assistant login | The server's own, separate login to Home Assistant, for the web app only (media controls, trigger buttons, entity pickers). Its tokens live in the server's data folder, outside the database and its backups. The device never uses it. | Home Assistant session |
| Home Assistant status | Where a Home Assistant connection stands: `logged_out`, `connecting`, `connected`, `unreachable`. Once a connect attempt has failed it stays `unreachable` through every retry until a connect succeeds; `connecting` is said only for the first attempt after boot, a newly saved login or Wi-Fi back (R43), so no page blinks between the two. | Sync state |
| Entity watch | A slice's ask to be told when one Home Assistant entity's state or attributes really change; one subscription covers every watched entity and is sent again after each reconnect. | |
| Sent again | An entity state that comes back from the subscription a (re)connect sends, within the quiet window (`kHaQuietMs`, 3 s) after Home Assistant accepts the socket: `EntityState::is_resent`. Not a change from outside, so a watcher does not act on it as one (a light did not just turn on). | |
| Quiet window | The 3 s after Home Assistant accepts the socket (`kHaQuietMs`) in which the (re)connect's states come in as sent again; by its end every state that changed while Home Assistant was away has come, so one that didn't come is unchanged. Presence stays unknown in it until the sensor's state comes (an old `on` must not light an empty room). | Sent again |
| Outgoing allowlist | The only addresses the board's Home Assistant code sends a request to: Home Assistant's URL, the URL of a login in progress and the server address. A request to any other host (an `entity_picture` on another host, say) is refused (`outgoing_refused`) before anything is sent, and logged by host and port only. | |
| Entity picker | The layer every Home Assistant choice opens: search by name or entity id, domain segments, tap a row. | |
| Home Assistant settings | The `ha_settings` record (seed id `main`): media player, presence sensor, reference light, reference max, notify action, auto workout music. A record, so the device and the web app both edit it. | Training settings |
| Home Assistant choices | The presence sensor, reference light and reference max as the screen uses them; kept in the `ha_settings` record since plan 6c. Before 6c they lived in NVS `display`: the first 6c start moves them into the record once (marker `ha_moved`) and leaves the old keys in place, unread from then on. | Home Assistant settings |
| Trigger record | One trigger button as a `trigger` record: label (at most 16 characters, counted as UTF-8 characters, so å or 跑 is one; a default label cut from the entity's name at the last word boundary within them), entity, place in the list, whether it is the workout music. A default label shows in the hint style on the button's page until the owner types one: it still follows RUNS. | Trigger button |
| Auto workout music | The option that runs the workout music trigger by itself when a session starts (default off). Once per session; the run shows on the session's media bar as a trigger tap (Sending…, Done, or why it failed: Home Assistant not connected at the first set says Can't reach Home Assistant and is not tried again; R44). | Workout music |
| Brightness | The screen's level while lit and not dimmed, 10 to 100 % in 5 % steps (device setting). With light follow on it is the screen ceiling. | Screen floor |
| Screen floor | With light follow: the screen's level at the light's dimmest (default 10 %, never above the brightness). esp32-music-display's SCREEN AT LEAST. | Auto-dim |
| Screen ceiling | With light follow: the brightness itself, shown a second time on the light follow page. | Reference max |
| Night | For light follow's light-off rule: Home Assistant's `sun.sun` is `below_horizon`. Unknown counts as day. | Sleep schedule |
| Wake window | 30 s of light after a touch on a screen kept dark (sleep hours, or the light off at night); each touch restarts it. Whenever a lit screen stops being due on (the sleep hours begin, the light keeps it off, STAY ON WHILE SOMEONE IS THERE turned off, ‹ HOME from the session screen), it opens from the last touch, so the screen never goes black under a finger. | Screen timeout |
| Arrival | The presence sensor or the reference light turning on: the screen wakes and the timeout counts from then (not in the sleep hours, unless Stay on while someone is there). | |
| Presence sensor | The Home Assistant binary sensor (device class occupancy, presence or motion) that says whether someone is in the room, and the Settings → SCREEN row and page where it is chosen (renamed from "Wake on presence": the sensor also turns the screen off, and that comes first; UX review 2026-12-26). The row reads the sensor's name, or Off with none (None on the page's sensor row and in the picker). The page's PRESENCE SENSOR row, and each sensor's row in its picker, say **Someone there** or **No one there** (for `on` / `off`). While presence is unknown the row says **Unknown** (dim) and the page shows only why (a warn line: the sensor unavailable, Home Assistant can't be reached; dim while connecting or before the sensor's first state) and that the screen works as without a sensor (WakeOnPresence.dc.html). | Alert wake |
| Stay on while someone is there | The Sleep page's switch, shown only with a presence sensor: the sleep hours give way while the sensor says someone is there (NVS `on_if_occupied`, default off). | Kept on |
| Follow fade, dim fade | How the backlight moves: to a new light follow level over 1 s; to the auto-dim level over 60 s. | |
| Stats sensors | `sensor.workout_last_session` and `sensor.workout_week`, the two states the device sets in Home Assistant (REQUIREMENTS T7), named there **Last workout** (the last session's start, routine and variant) and **Workouts this week** (training days this week against the weekly target). Home Assistant takes them only from an administrator user; for another the Home Assistant page says **Stats in Home Assistant need an administrator user**. | Notify action |
| Trigger buttons page | Settings → HOME ASSISTANT → Trigger buttons: the buttons in their order, ADD TRIGGER BUTTON and the auto workout music switch. | Trigger button page |
| Trigger button page | One trigger button's page: Label (default: the entity's name), Runs (the entity), the Workout music switch, SAVE and DELETE TRIGGER BUTTON. | Trigger buttons page |
| Triggers row | MUSIC's TRIGGERS: one button per trigger button in their order (the workout music one with the music glyph, the others a bolt); a tap runs it. | Media bar |
| Trigger tap | What a tap on a trigger button shows, and only what Home Assistant answers: Sending… (pressed, no second tap on that button), Done (2 s) or why it failed (4 s): Can't reach Home Assistant (not connected, or the connection dropped), Home Assistant didn't answer (connected, no answer in 10 s), Home Assistant couldn't run it (warn), or Log in to Home Assistant first (dim: a to-do). With Home Assistant away the button is dim and the tap says why at once. Each button sends on its own; on MUSIC the TRIGGERS line says the latest tap's words, and the media bar's WORKOUT MUSIC button says them in the song's two lines. | Trigger button |
| Character count | The quiet `{0}/{1}` by the field on the keyboard page of a field the keyboard stops at (a trigger button's label: `9/16`), so the keys stopping at the limit is no surprise. Counted in characters (UTF-8 code points). | |
| Music player | Settings → HOME ASSISTANT's row and picker for the media player the music controls drive (`ha_settings.media_player`). | Media player |
| Notify action | The Home Assistant `notify.*` action that gets the reminder and heads-up, picked in Settings → HOME ASSISTANT → Notify (None: no notification). Its name on screen comes from its id: `notify.mobile_app_phone` is Phone; `notify.notify` is Default notifier. | Reminder |

## Device screens

| Term | Meaning | Not to be confused with |
| --- | --- | --- |
| Status bar | The 32 px strip at the top of a tab page, with a 1 px line under it: the time on the left, the status word on the right. | Header |
| Header | The 56 px bar at the top of a page, with a 1 px line under it. Two kinds: the Pairing header (a `‹` chevron in a 48 px target, then the title) for a page with a title; the Keyboard header (`‹ BACK`, no title) for a page without one. | Status bar |
| Boot screen | The screen from power-on until the app's first screen (Boot.dc.html): the reticle with the training coefficient, the boot lines and the verdict. The start-up Wi-Fi join happens on it (no separate joining page); a safe start shows its own state of it (RESTARTS, START AGAIN). | Safe start |
| Boot line | One real start step on the boot screen, typed as it happens: DISPLAY, TOUCH, TRAINING LOG (its record count, or "Can't read" under it when the journal is unavailable), NETWORK (SEARCHING, JOINING, CONNECTED, CAN'T JOIN, NOT SET UP) and CLOCK (the time); SKIPPED in a safe start. | Event log |
| Training coefficient | Days since the last session ÷ the reminder's days × 100, rounded and capped at 300 (2 of 3 days: 67; 7 days: 233); 0 with no session yet or the reminder off; `--` until the clock is set. Its hue: CLEAR under 100, CLOUDING 100–199, CLOUDED from 200. | Reminder |
| Verdict | The boot screen's reading of the training coefficient: NOT A TARGET, TRIGGER LOCKED when clear; ENFORCEMENT MODE: TRAINING, with the days without training, when clouding or clouded. | Suggestion |
| Status word | The status bar's right-hand word: the sync state (`SYNCED`, `3 WAITING`, `OFFLINE`, `NOT PAIRED`, `SYNC STOPPED`). | Sync state |
| Sync state | What the status word and Settings → Server say about sync: synced, N waiting, offline, not paired, sync stopped (refused by the server, or the journal full). | Status word |
