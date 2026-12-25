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
| Exercise picture | The movement drawn as a pictogram: start pose faint, end pose solid, the weight in the accent; or an uploaded image (web app). | Muscle icon |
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
| Rest alarm | The sound for the end of a rest (Off, Chime, Pulse, Bell, Triple beep), kept in the `settings` record as `rest_alarm`. Today the web app plays it only from Settings, where it is picked; playing it when a rest runs out comes with logging on the web (plan 5b). The device has no speaker: at the end of a rest its readout counts up. | Rest timer |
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
| Weight chip | One removable plate for a dumbbell handle (owner's word), defined by you: its weight and how many you own. | |
| Handle | The dumbbell bar the chips slide onto, defined by you like the chips: name, weight, how many you own; one is the default. Its weight counts in the exercise weight. | |
| Dumbbell view | The drawing, on tap of a dumbbell exercise's weight, of one dumbbell with the weight chips to load on each side. The weight is per dumbbell. Titled DUMBBELL LOAD on screen; it also offers the other load the owned chips make (USE). | |
| How-to layer | The look layer behind the session screen's how-to button and the exercise editor's How to row, headed HOW TO · the exercise's name (two lines before a long name is cut): the exercise's picture with its note beside it (NOTE), then its how-to (STEPS) at full width, a step a line, its typed number hanging left of its wrapped lines; without a note, STEPS stands beside the picture. The body scrolls, a 2 px thumb at its right. | Exercise how-to |
| Session screen | The screen for logging sets: the session's exercise list with one shared form beside it, for the selected exercise. | Session |
| Media bar | The 56 px strip at the foot of the session screen, a line over it, with the music controls: previous, play/pause (ringed by the track position), next, and the song. | Status bar |
| Play ring | The round play/pause button, ringed by the track position: ticks round a 76 px disc on MUSIC, a plain ring in the media bar. | Media bar |
| Volume bar | MUSIC's row of 24 rising segments, lit up to the volume; a tap or a drag sets it. | Level bars |
| Session pill | The status bar's `● ROUTINE B · B1`, shown on every tab while a session runs; a tap goes back to it. | Status word |
| Code boxes | The row of one box per digit that shows a code being typed (the pairing code): filled, the caret box (where the next digit goes), empty, or all marked wrong. | Text field |
| Number pad | The on-screen digit keys (1–9, then 0 and delete) under the code boxes or the code field. The empty cell left of the 0 can hold an action key (VERIFY on the Home Assistant page's two-factor step). | Keyboard |
| Layer | A box over the screen, one of three kinds (DESIGN-LANGUAGE "Close or back"): a look or quick choice (a frame with × as its only exit), an edit page (a full page with ‹ BACK and a button that says its effect), a confirm box (CANCEL and the named action). | Menu |
| Toggle | An outlined button that stays on or off, several of a group at once (the exercise editor's secondary groups). | Switch row |
| Drag handle | The grip (six dots) at the right end of a row in the routine editor's REORDER mode. A press on it lifts the row at once (a long press anywhere on the row too): the lifted row follows the finger, the others slide to open the gap where it would land, the list scrolls by itself near the page's top or bottom edge, and the release drops it there. Each row moves within its own list (the main list with the variant block, or its variant). | Handle |
| Split button | A button in two parts: the main action, and a chevron that opens a menu of the rarer actions for the same thing. | |
| Split bar | HOME's full-width foot bar, a line over it: the main part shows the suggestion (NEXT, the routine, its variant) or the running session (IN PROGRESS) and opens it; after a divider a narrow chevron part opens OTHER ROUTINE. The split button's pattern as a bar. The web dashboard's bar is one (NEXT or IN PROGRESS), without the chevron part until the web session. | Split button |
| Web app | The server's web page: the full interface for editing and graphs. The device is the simplified one. | Server |
| Side menu | The web app's 220 px navigation on wide pages, with the device status and the account at its foot. | Tab bar |
| Tab bar | The web app's five bottom tabs below 900 px (HOME, STATS, ROUTINES, EXERCISES, MORE). | Side menu |
| MORE page | The phone's list of EQUIPMENT, SETTINGS and LOG OUT under the device status. | Settings (the tab) |
| Drag handle (web) | The device's Drag handle, in the web app: the dotted grip on a row of the routine editor (wide: at each row's start; phone: at the end of each row in REORDER mode). Held and dragged with a mouse, a finger or a pen, it moves the row to another place of its own list; the arrow keys on it move the row one place. Read out as "Move …". | Handle |
| Replica | The web app's in-memory copy of every record, pulled with `/changes`; pages read it, edits go to the server first. | Training store |
| Graph points | The numbers behind a graph, computed by the server; the device draws them. | |

## Data and sync

| Term | Meaning | Not to be confused with |
| --- | --- | --- |
| Journal | The device's durable record store on its flash: every exercise, routine, session and set, as records with ids. | Event log |
| Seed data | The owner's exercises, Routines A and B, the rotation, the settings, the default dumbbell handle and the two weight chips, with fixed ids in `protocol/seed.json`, applied by the server on every start (an edit or hide wins) and by the device on its first start; editable like any record. | |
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
| Logged record | A stored `set` or `session` as a web write sees it: a set is never replaced, a session only hidden or shown with its stored data; anything else is refused (`logged_record`). | Pulled record |
| Sync marks | `meta.json`'s acknowledged sequence number, pull cursor and database id, written together. | |
| Server address | The server's host and port as typed on the device; plain HTTP. | |
| Refused record | An own record the server refuses with `invalid_record` at the batch's first place: the device skips it (its acknowledged sequence number moves past it), keeps it in the journal and counts it on the Server page. | |
| Hidden flag | A record's delete: the record is kept, hidden from lists, and decided by change time like any edit. | |
| Event log | The device's own diagnostic log in its log partition (as in the sibling projects). Not training data. | Journal |
| Changes channel | The one open WebSocket from the server to each client (`/api/v1/stream`), which only says "changes up to N exist" and the server's time; the client then runs its normal pull. When it is down, the scheduled sync cycle carries on. | Sync cycle |
| Server time | The server's clock, sent as `X-Server-Time-Ms` on every reply and in every changes channel message. The device sets its clock from it first (then SNTP, then Home Assistant's `Date` header); the web app counts against it through its server clock offset. | Record time |
| Server clock offset | The web app's estimate of server time minus its own clock, from the replies' `X-Server-Time-Ms` and their round trips. | |
| Rest end | When the running rest runs out: the last set's time plus its rest, or the session record's `rest.ends_at_ms` once `+1 MIN` moved it. Synced with the session, so the device and the web app show one countdown. | Rest timer |

## Screen and Home Assistant

| Term | Meaning | Not to be confused with |
| --- | --- | --- |
| Home Assistant | The owner's home automation server. Written out in full on screens. | Server |
| Media player | A Home Assistant `media_player` entity the music controls drive. | |
| Reference light | The light or light group entity the screen brightness follows. | |
| Reference max | The light brightness (e.g. 70 %) treated as "full": at or above it, the screen is at its full brightness. | Screen brightness |
| Light follow | The setting that makes the screen brightness follow the reference light (esp32-music-display's RELATIVE BRIGHTNESS, same rule). | Auto-dim |
| Screen timeout, auto-dim, sleep schedule, presence | As defined in esp32-music-display (`docs/features/screen_schedule.md` there). | |
| Home Assistant session | What the device keeps of its Home Assistant login, in NVS namespace `home_assistant`: the URL and user name (key `login`) and the access token, refresh token and expiry (key `tokens`). Never the password. Only Home Assistant's own refusal of the refresh token (`invalid_grant`, `access_denied`) ends it. | Web Home Assistant login |
| Web Home Assistant login | The server's own, separate login to Home Assistant, for the web app only (media controls, trigger buttons, entity pickers). Its tokens live in the server's data folder, outside the database and its backups. The device never uses it. | Home Assistant session |
| Home Assistant status | Where a Home Assistant connection stands: `logged_out`, `connecting`, `connected`, `unreachable`. | Sync state |
| Entity watch | A slice's ask to be told when one Home Assistant entity's state or attributes really change; one subscription covers every watched entity and is sent again after each reconnect. | |
| Sent again | An entity state that comes back from the subscription a (re)connect sends, within the quiet window (`kHaQuietMs`, 3 s) after Home Assistant accepts the socket: `EntityState::is_resent`. Not a change from outside, so a watcher does not act on it as one (a light did not just turn on). | |
| Outgoing allowlist | The only addresses the board's Home Assistant code sends a request to: Home Assistant's URL, the URL of a login in progress and the server address. A request to any other host (an `entity_picture` on another host, say) is refused (`outgoing_refused`) before anything is sent, and logged by host and port only. | |
| Entity picker | The layer every Home Assistant choice opens: search by name or entity id, domain segments, tap a row. | |
| Home Assistant settings | The `ha_settings` record (seed id `main`): media player, presence sensor, reference light, reference max, notify action, auto workout music. A record, so the device and the web app both edit it. | Training settings |
| Trigger record | One trigger button as a `trigger` record: label, entity, place in the list, whether it is the workout music. | Trigger button |
| Auto workout music | The option that runs the workout music trigger by itself when a session starts (default off). | Workout music |
| Brightness | The screen's level while lit and not dimmed, 10 to 100 % in 5 % steps (device setting). With light follow on it is the screen ceiling. | Screen floor |
| Screen floor | With light follow: the screen's level at the light's dimmest (default 10 %, never above the brightness). esp32-music-display's SCREEN AT LEAST. | Auto-dim |
| Screen ceiling | With light follow: the brightness itself, shown a second time on the light follow page. | Reference max |
| Night | For light follow's light-off rule: Home Assistant's `sun.sun` is `below_horizon`. Unknown counts as day. | Sleep schedule |
| Wake window | 30 s of light after a touch on a screen kept dark (sleep hours, or the light off at night); each touch restarts it. | Screen timeout |
| Arrival | The presence sensor or the reference light turning on: the screen wakes and the timeout counts from then (not in the sleep hours). | |
| Follow fade, dim fade | How the backlight moves: to a new light follow level over 1 s; to the auto-dim level over 60 s. | |
| Stats sensors | `sensor.workout_last_session` and `sensor.workout_week`, the two states the device sets in Home Assistant (REQUIREMENTS T7). | |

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
