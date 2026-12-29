# Requirements: workout display

Draft, 2026-12-24, from the owner's first description. This lists what the product must do, not how it is built
(that is the design spec: `docs/superpowers/specs/2026-12-24-workout-app-design.md`).

Each requirement is marked:
- **Owner**: said by the owner.
- **Proposed**: filled in while writing this up, for the owner to confirm, change or strike.

Open questions are numbered `Q1`, `Q2` … (section 11). Terms are defined in [GLOSSARY.md](GLOSSARY.md).

## 1. Purpose

A touchscreen at home (Guition ESP32-4848S040, the same board as esp32-music-display and esp32-commute-simple) for
planning and logging strength training. You define your exercises and routines, log what you did, and the display
tells you which routine to do next and when it is time to train again. A small server on the home network keeps the
history safe and draws graphs from it. The display also works as a Home Assistant panel: music controls, and a screen
that dims and sleeps with the room.

## 2. Principles

| ID | Principle | Source |
| --- | --- | --- |
| P1 | **Never lose a logged set.** Whatever the network does, data stays on the device until the server has confirmed it. | Owner |
| P2 | **Routines are free-form.** A routine is any named collection of exercises; it is not tied to a weekday or a plan. | Owner |
| P3 | **Simple and elegant sci-fi.** Calm, clean interface in the spirit of Psycho-Pass's devices (`docs/DESIGN-LANGUAGE.md`), dark and light mode. | Owner |
| P4 | **Keep it simple.** Small data, lightweight server, local network. | Owner |
| P5 | **Everything adjustable in the app.** Targets, reminder days, the reference brightness: no value is hard-coded where the owner said "should be adjustable". | Owner (weekly target); Proposed (the rest) |

## 3. Exercises (owner's word: "workouts")

| ID | Requirement | Source |
| --- | --- | --- |
| E1 | Define an exercise: name, weight, sets, reps. | Owner |
| E2 | Each exercise is categorized by muscle group, so the app can reason about what was trained. | Owner |
| E3 | An exercise can have one primary and several secondary muscle groups (bench press: chest; triceps, front delts). The suggestion weighs primary more. | Proposed |
| E4 | The muscle group list is fixed, built in and simple: chest, back, shoulders, biceps, triceps, forearms, abs/core, quads, hamstrings, glutes, calves, traps; with the synergy and antagonist pairs from section 6. | Owner (2026-12-24: "we don't need overly complex or detailed muscle groups") |
| E5 | An exercise records its equipment (dumbbell, barbell, bodyweight, machine), so the dumbbell view (E7) knows when it applies. | Proposed |
| E6 | Weight in kg. A dumbbell exercise's weight is **per dumbbell**, not the total (8 kg = one dumbbell of 8 kg). | Owner (2026-12-24) |
| E7 | **Dumbbell view:** tapping a dumbbell exercise's weight shows a drawing of the dumbbell with the weight plates to load on each side, made from the plates you own. | Owner |
| E8 | **Weight plates are user-defined:** you list your own weight plates (weight, how many you own). | Owner |
| E13 | An exercise has an optional short name (up to 5 letters, e.g. DEADS, CURL) for the session's exercise strip; default: the first word cut to 5 letters. | Proposed (mockups, 2026-12-24) |
| E14 | **Exercise note:** the owner's own short reminder per exercise (e.g. "Seat at 4", "Grab the 8 kg pair"), up to 160 bytes, shown under NOTE in the session's how-to layer and edited on the device (keyboard) or the web app. How the movement is done is not the note: that is E17. | Owner (2026-12-24); meaning narrowed 2026-12-25 (E17) |
| E15 | **Exercise image:** each exercise has a picture of the movement. Built-in pictograms for the owner's exercises, one consistent style (wireframe, owner 2026-12-24: dashed start pose, accent end pose, the weight as a target; side view, sideways moves from the feet end); the web app can replace one with an uploaded image, which the server converts for the device. No gradients on the device. | Owner (2026-12-24); style Proposed |
| E16 | **Your own exercises (owner, 2026-12-24: "it should be possible for me to define my own exercises"):** create, edit and delete exercises freely, on the device and in the web app; the owner's exercises and Routines A and B (`docs/OWNER-ROUTINE.md`) are there by default from the first start, with their built-in pictures (owner: "the ones I have defined should be available by default"), and stay as editable as any new one. A new exercise has a name, primary and secondary groups, equipment, rest, note, steps (E17); its picture is uploaded in the web app, and until then it shows its muscle group icon *(my call)*. Deleting one keeps the sets already logged with it (P1). | Owner (2026-12-24) |
| E17 | **Exercise how-to (owner, 2026-12-25: "add description on how to perform each exercise"):** every exercise has its steps (STEPS on screen; `how` in the record): how to do it, one step per line, up to 600 bytes of plain text. Every seeded exercise comes with its steps (seed revision 1). Edited in the web app (Exercises page, the routine editor); read on the board in the session's how-to layer and from the exercise editor's How to row. Design: `docs/superpowers/specs/2026-12-25-exercise-how-design.md`. | Owner (2026-12-25) |
| E12 | **Muscle group icons:** every exercise and routine shows an icon of the muscle groups it trains, so a back + biceps day and a chest + triceps day are told apart at a glance. | Owner (2026-12-24) |
| E12a | The icon is a small body map: front or back figure, primary group solid, secondary groups faint; a routine shows front and back together with all its exercises' groups. | Proposed |
| E9 | **Handles are user-defined too:** you list your handles (name, weight, how many you own). The exercise weight includes the handle: 8 kg with a 1 kg handle = 3.5 kg of plates on each side. | Owner (2026-12-24) |
| E9a | A dumbbell exercise can name its handle; otherwise the view uses your default handle. Plates split evenly on both sides, heaviest nearest the grip. | Proposed |
| E10 | The view loads as many dumbbells as the exercise uses (default 2) and checks you own enough handles and plates for all of them. | Proposed |
| E11 | **Rounded load:** the plates often can't make the exact weight (a 1.25 kg handle never gives exactly 8 kg), so the view rounds to the nearest weight the handle and plates can make and shows it (`7.75 kg ≈ 8`). | Owner (2026-12-24) |
| E11a | A tie goes to the lighter load; the next heavier load is shown small beside it. The logged weight stays what you entered (8 kg) *(my call)*. | Proposed |

## 4. Routines

| ID | Requirement | Source |
| --- | --- | --- |
| R1 | Create a routine with any name, from chosen exercises, in an order. | Owner |
| R2 | Routines have a type for categorizing (e.g. full body, push, pull, legs, upper, lower; user-defined allowed). | Owner (type); Proposed (the list) |
| R3 | A routine is not bound to a day. | Owner |
| R4 | A routine may hold **variants**: a rotating block of extra exercises (A1 / A2) that alternates each time the routine is done, as in the owner's Routine A/B plan. | Owner (2026-12-24: "if you can find a good UX for this"); UX in the design spec, "Variants" |
| R5 | A **rotation** (optional): an order routines follow (A → B → A …), which the suggestion uses first. | Proposed, from the owner's routine notes |
| R6 | A routine sets each exercise's sets and reps; the weight is not fixed per routine (see S4). | Proposed |
| R7 | **Routines and exercises are edited on the device too**, typing included (names). Where possible the input stays simple: −/+ for numbers (sets, reps, rest, weight), picking from lists (exercises, muscle groups, routine type), reordering by drag and drop (a drag handle per row in REORDER mode; owner 2026-12-25: "can you make reorder drag and drop instead? for exercises", replacing move up/down); the on-screen keyboard only for names. | Owner (2026-12-24, 2026-12-25) |

## 5. Sessions (doing a routine)

| ID | Requirement | Source |
| --- | --- | --- |
| S1 | Open a routine (or the suggested one), move through its exercises, log each set's actual weight and reps. | Proposed (the owner's "logs" implies it) |
| S2 | Each logged set is written to the device's storage at once (power-safe). | Owner (P1) |
| S3 | A session in progress survives a reboot and resumes. | Proposed |
| S7 | **No start, no finish:** logging the first set starts a session; 2 h without a logged set ends it (adjustable). Opening a routine starts nothing. | Owner (2026-12-24) |
| S8 | A session counts once, for the day it **started**, even if it runs past midnight. | Owner (2026-12-24) |
| S9 | The session screen is a list of the session's exercises with one shared form beside it: tapping an exercise shows its form; the list stays in view. Rest runs inside the form. | Owner (2026-12-24, asked for list + form); Proposed (the layout) |
| S6 | **Move freely between the session's exercises:** go back and forth between them in any order, not only the next one; each shows its own progress (sets done). | Owner (2026-12-24) |
| S4 | **The weight carries over:** an exercise starts at the weight you last logged for it (15 kg today, 14 kg tomorrow → 14 kg next time). The weight in its definition is only the first-time value. | Owner (2026-12-24) |
| S4a | Carried per exercise, whichever routine it was done in; per set number (set 2 starts at last time's set 2, a new set at the last set's weight); reps carry over the same way. | Proposed |
| S5 | **Rest timer:** each exercise has its own rest time; the timer starts by itself when a set is logged. The device makes no sound (no speaker); the web app on the phone plays an alarm when the rest runs out, a predefined sound the owner picks in Settings. | Owner (2026-12-24) |
| S5b | **Rest never blocks the form:** during rest the next set's weight and reps stay editable; logging during rest logs what the form shows and ends the rest. The countdown is its own block directly above the log button (it answers "when is my next set"), with a progress line and a +1 MIN button; the log button never changes with it. | Owner (2026-12-24) |
| S5a | The rest time is set on the exercise and can be changed per exercise in a routine; the end shows on screen (the screen wakes; no flashing). One +1 MIN button; logging the next set ends the rest, so there is no skip button. | Proposed; owner (2026-12-24: +1 min, no label) |

## 6. Next-routine suggestion

| ID | Requirement | Source |
| --- | --- | --- |
| N1 | Suggest which routine (and variant) to do next, based on what was trained before. | Owner |
| N2 | If a rotation is set, follow it: alternate routines, and alternate variants whenever a routine repeats (owner's example: A1 → B1 → A2 → B2 → A1 …). | Owner (routine notes) |
| N3 | Without a rotation, rank routines by how rested their muscle groups are (least recently trained first; a group trained less than ~48 h ago counts against the routine). | Proposed |
| N4 | Use the owner's pairing rules as hints: synergistic (chest + triceps, back + biceps), antagonistic (chest + back, biceps + triceps). | Owner |
| N5 | Abs/core: aim for 2–3 sessions a week, preferably on pull or leg days; the suggestion notes when core is due. | Owner |
| N6 | The suggestion says why in one short line ("Back and legs rested 3 days"). | Proposed |

## 7. Training target and reminders

| ID | Requirement | Source |
| --- | --- | --- |
| T1 | A weekly target, default 2 a week, adjustable; counted in training days of any routine (the owner's goal: two lit dots each week). | Owner |
| T2 | Reminder: "you haven't worked out in X days" (X adjustable). | Owner |
| T3 | Heads-up before that: "X days is close, get ready", by default 1 day before X, adjustable. | Owner |
| T4 | **Reminders take over the board's screen:** the reminder or heads-up shows full screen over whatever shows and stays until tapped away (DISMISS; not again that day); then HOME's notice under LAST SESSION remains. Never during a session (it waits), never in the sleep hours (it comes when they end; with the schedule off, as soon as it is due), never a sound; in an empty room the screen stays dark (presence wins). GLOSSARY "Reminder takeover". | Owner (2026-12-28: "You can show it on the monitor to take over the screen at large, so that it requires a manual tap to dismiss it, no need for home assistant sound, so this reminder can show from the sleep schedule yes"; "There should never be an alarm that remind me to workout") |
| T5 | ~~Also sent as a Home Assistant notification (a `notify.*` action you pick), so they reach the phone.~~ Dropped 2026-12-28: no Home Assistant notice for the reminder (T4); the notify action is the rest alarm's. | Owner (2026-12-24; dropped 2026-12-28: "no need for home assistant sound") |
| T7 | **Home Assistant stats, kept small:** Home Assistant can show when you last worked out and which routine it was (and, cheaply, training days this week against the target; Home Assistant shows "days since" itself). | Owner (2026-12-24: "don't want to over engineer it") |
| T6 | **Home screen when not working out: a binary heat map** of training days: seven dots per week, one per day, Monday first, lit if you trained that day (no shades). A week with as many lit dots as the weekly target (2) is fulfilled and marked. | Owner (2026-12-24) |

## 8. History and graphs

| ID | Requirement | Source |
| --- | --- | --- |
| H1 | Graphs from the logged data. | Owner |
| H1a | The server computes each graph's data points; the device reads those points and draws the graph itself (not an image from the server). | Owner (points); Proposed (device draws, reasons in the design spec, "Graphs") |
| H2 | Stats (owner approved 2026-12-24, `docs/mockups/STATS-AUDIT.md`): per exercise the top set per session (weight with its reps, new bests marked); per muscle group sets per week (main counted, helping shown lighter); overall training days vs target (heat map, fulfilled weeks). Each exercise also shows how many sessions it was done in the range (owner). Each view has a range: device 4W, 12W, 1Y, ALL; web 4W, 12W, 6M, 1Y, ALL (owner: longer than a year). | Owner |
| H4 | The web app has a dedicated Stats page: one range switch for every chart, a small chart per exercise (click for detail and volume), muscle groups, consistency, and the session log where a session can be hidden. | Owner (2026-12-24) |
| H3 | The device keeps the last graph points it received, so graphs show while the server is unreachable. | Proposed |

## 9. Server and sync

| ID | Requirement | Source |
| --- | --- | --- |
| Y1 | A server stores everything the device logs. | Owner |
| Y2 | Runs in one lightweight Docker container, mainly on the local network. | Owner |
| Y3 | The device keeps data locally until the server confirms it; it never deletes unsynced data, and syncs again when the server is back. | Owner |
| Y4 | Sync is a small HTTP JSON API with SQLite on the server, not WebDAV (reason in the design spec, "Sync"). | Proposed (owner asked whether WebDAV fits) |
| Y5 | Exercises and routines are editable on the device **and** on the server's web app; sync goes both ways, the later change wins. | Owner (2026-12-24) |
| Y7 | The web app is the full interface; the device is a simplified interface to the same data. | Owner (2026-12-24) |
| Y8 | The web app is plain HTTP on the local network at first; built PWA-ready, so HTTPS later makes it installable. | Owner (2026-12-24) |
| Y9 | The web app is reachable by anyone on the network but needs a login: user name and a simple password. | Owner (2026-12-24) |
| Y10 | Several web logins, if nearly free: yes, several accounts that all see the same training data. Separate training data per person is not included (the device, heat map, suggestion and sync would all have to know whose data it is). | Owner (2026-12-24: "if it costs almost nothing"); Proposed (where the line is) |
| Y11 | **The web app does everything the device does** (owner, 2026-12-24), so training away from home works without the device: over Tailscale the owner logs sessions on the phone (log a set, carried weight, rest timer, dumbbell view, undo, switching exercises), sees the suggestion and the week, and edits everything. Sets logged on the web are records like the device's and reach the device on its next sync. Only the device-bound parts stay device-only: screen brightness, screen rotation, presence, light follow. Music and trigger buttons work on the web when Home Assistant is reachable. | Owner (2026-12-24) |
| Y6 | The device shows sync state (synced / N waiting / server unreachable) somewhere quiet. | Proposed |
| Y12 | **The device stays fully usable with the server down:** logging sets, the rest timer, routines, the history already on the device and every Home Assistant feature keep working; only sync waits (the outbox holds the records) and catches up when the server is back. Nothing on the device blocks on, or waits for, the server. | Owner (2026-12-25, relayed from the esp32-music-display session: "note that if the server is down you should still be able to use the device") |
| Y13 | **The server is for workout data, real-time sync and time:** its time goes out in every reply; the device takes its clock from it first, SNTP as the fallback, Home Assistant's `Date` header as another source. | Owner (2026-12-25, relayed from the esp32-music-display session) |
| Y14 | **Real-time sync:** a logged set, `+1 MIN` or a rest's start reaches the other side at once. The server keeps one open channel to each client that only says "changes up to N exist" (the client then pulls); the rest is synced as its end time and counted against server time, so the board and a phone show the same countdown. Channel down → the scheduled sync carries on; server down → the device counts on its own clock (Y12). | Owner (2026-12-25: asked whether it is possible); design from esp32-music-display's advice, Proposed |

## 10. Home Assistant and the screen

Copied from esp32-music-display ("NERV OS") where it exists there.

| ID | Requirement | Source |
| --- | --- | --- |
| A1 | Log in to Home Assistant from the device, as esp32-music-display does (login flow, tokens, WebSocket, mDNS discovery). | Owner |
| A2 | **Music controls:** control a Home Assistant media player (play/pause, next, previous, volume), e.g. during a session. | Owner |
| A2a | While training the music shows the song, the artist and whether it is playing; not the media player's name (that stays in settings). | Owner (2026-12-24) |
| A3 | **Auto sleep and auto dim**, as esp32-music-display offers (screen timeout, auto-dim level, sleep schedule). On the device auto-dim is a page (DIM AFTER, DIM BY, SLEEP HOURS ONLY), not the Settings mockup's `Dim after` stepper (provisional, controller's pick 2026-12-25, owner to confirm). | Owner; the page Proposed |
| A4 | **Presence sensor**, as esp32-music-display uses it (occupied keeps the screen on, arrival wakes it, only a real `off` counts), and **presence has priority**: a vacant room turns the screen off after Screen off after from the later of going vacant and the last touch, also during a session and with Never (then 30 s), since with no one there the screen need not stay on. Home Assistant down, or the sensor `unavailable` / `unknown`: presence is unknown (never assumed vacant, no last state kept) and the screen works as without a sensor (the timeout from the last touch, sleep hours, auto-dim, the session hold). | Owner; priority Owner (2026-12-26) |
| A5 | **Follow a light:** the screen brightness follows a chosen light or light group entity, relative to a reference maximum. With reference max 70 %, the light at 70 % or more → the screen at its full brightness; the light at 35 % → the screen at half. | Owner |
| A6 | Light turned off (all lights in the group off) → screen off **at night** (Home Assistant's `sun.sun` below the horizon; by day a light that is off gives the brightness), as esp32-music-display's owner rule; *Screen off when the light is off* can be turned off (then the screen floor). Light dim → screen dim. (provisional, controller's pick 2026-12-25, owner to confirm: night only) | Owner; night only Proposed |
| A7 | The follow maps onto the user's own brightness range (a floor so it stays readable while the light is on, a ceiling). | Proposed |
| A8 | How A5 combines with A3/A4: sleep hours and the timeout can still turn the screen off; auto-dim never makes it brighter than the light says. | Proposed |
| A9 | **Trigger buttons** as in esp32-music-display: each runs a Home Assistant script, scene, automation or button you pick (e.g. your shuffle script). | Owner (2026-12-24) |
| A10 | A **workout music** trigger: tied to your Home Assistant script that plays the Plex workout playlist; shown on the session screen. | Owner (2026-12-24) |
| A11 | Option: run the workout music trigger by itself when a session starts (default off). | Proposed |
| A12 | **Every Home Assistant choice is set on the device or the web app**, picked from a list: notify action, media player, reference light, presence sensor, trigger buttons. | Owner (2026-12-24) |
| A13 | **Home Assistant runs direct on the device**, not through the workout server: media player, presence, auto sleep and dim, light follow, trigger buttons, notifications and the stats sensors talk to Home Assistant themselves (A1 as written). | Owner (2026-12-25, relayed from the esp32-music-display session) |
| A14 | **The web app reaches Home Assistant through the server's own, separate login** (a second login, server-side, web only): media controls, trigger buttons and the entity pickers. The device never depends on it. | Owner (2026-12-25, answered to the plan 6 question "How should the web app reach Home Assistant?": "Server's own login") |
| A15 | **Screen rotation**, as esp32-music-display offers: the picture turned 0°, 90°, 180° or 270° so the board can hang turned; touch follows; set on the device (Settings → SCREEN), applied at once and at every start. | Owner (2026-12-28: "rotation of screen should be supported too, see how nerv os implemented it") |

History of section 10: on 2026-12-25 the owner first approved a server-hosted Home Assistant connection for both the
device and the web app ("do that then"); later the same day that was replaced by A13 (device direct) and A14 (the
web app through the server's own login). A1 stays as written. Design: `docs/superpowers/specs/2026-12-25-home-assistant-design.md`.

## 11. Open questions

| ID | Question |
| --- | --- |
| Q1 | ~~Where do you define exercises and routines?~~ Answered 2026-12-24: device and web app (Y5, Y7). |
| Q2 | ~~Graphs where?~~ Answered 2026-12-24: the server computes points, the device draws them (H1a). |
| Q3 | ~~Muscle groups?~~ Answered 2026-12-24: the fixed simple list (E4). |
| Q4 | ~~kg?~~ Answered 2026-12-24: kg, per dumbbell, user-defined weight plates (E6–E8). The weight includes the handle (E9). |
| Q5 | ~~Variants?~~ Answered 2026-12-24: inside the routine, with a good UX (R4). |
| Q6 | ~~Rest timer?~~ Answered 2026-12-24: per exercise, starts after a set is logged (S5). |
| Q7 | ~~Reminders to the phone?~~ Answered 2026-12-24: yes, plus small stats in Home Assistant (T5, T7); the notify action is picked in settings (A12). Changed 2026-12-28: the reminder takes over the board's screen instead (T4); the stats stay. |
| Q8 | ~~More from esp32-music-display?~~ Answered 2026-12-24: trigger buttons, incl. a workout music trigger (A9, A10). |
| Q10 | ~~Web app protection?~~ Answered 2026-12-24: reachable by anyone on the network, with a simple password login; several logins (Y9, Y10). |
| Q9 | ~~Which serial port is this project's board?~~ Answered 2026-12-24: `/dev/cu.usbserial-16` (`CLAUDE.md` → "Device"). |
