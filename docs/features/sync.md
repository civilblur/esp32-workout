# Sync

The device sends its own records to the server and takes the web app's changes back, so a logged set reaches the
server minutes after it is logged (REQUIREMENTS P1) and the web app's sets reach the device (Y11). Nothing is ever
lost or stored twice: the server applies R9 to every version, and the device moves its marks only on replies it read.

## What it does

- **Pairing.** The owner types the server address and the 6-digit pairing code; `POST /api/v1/pair` (interactive)
  trades the code for a device token, kept in NVS namespace `sync`, key `token` (the address: key `server`, as
  `to_shown_text`). A different address forgets the token (a token is one server's); unpairing forgets it too. The
  journal and its marks always stay.
- **The sync cycle** (GLOSSARY "Sync cycle"), one at a time, when paired, not rejected, the link up and the journal
  not unavailable:
  - push: the outbox from the acknowledged sequence number in batches of at most 50 (`POST /api/v1/sync`), each
    judged by `judge_push`: acked → the ack moves to the batch's last seq and the next batch goes; a record fault at
    index i > 0 → the first i records go alone first; at index 0 → that record is refused (GLOSSARY "Refused
    record": logged, counted, the ack moves past it, it stays in the journal); another database → see below; 401 →
    not paired (`is_rejected`); no reply, 429 or 5xx → offline; any other refusal → refused.
    When the HTTP client gets no reply to a push, `GET /api/v1/device` (no body) asks whether the device is still
    paired: the server answers a revoked token's 401 without reading the body, so a large push can fail before the 401
    is read. 401 → not paired; anything else → offline. A push that ran past the deadline asks nothing.
  - pull: `GET /api/v1/changes` from the pull cursor, 100 records a page, without this device's own records. The page
    goes to `TrainingStore::store_pulled` in chunks of at most 25 (`PulledChunks`): a chunk the journal refuses goes
    again one record at a time and the refused one is skipped (its id logged), so the pull never stalls. Only after the
    page's records are on flash the cursor moves to the page's `next`. A page that can't be read is asked again with
    half the limit, down to 1, then refused.
  - A read-only journal still pushes (its marks stay in memory for the run) and never pulls; its cycle ends as
    `paired`, never `SYNCED`: no status word, `Paired` on the Server page.
- **Another database** (a restored backup: the reply's `db_id` differs from the marks'): the marks become
  `{0, new id, 0}`, the whole journal goes again and the pull starts from 0. The first `db_id` a device sees is
  adopted without a reset; a device that has only pulled learns it from the pull, so it notices a restore too.

## On screen and in the app

The status bar's word (GLOSSARY "Status word") is `make_status_word` of the service's status, on every tab and on the
pages over a tab; it changes in place when the status does. The session screen has no status bar, and nothing on it
listens to sync: an ack never touches LOG. A pulled page's append is a write like any other, so a tap on LOG while it
is written greys LOG until it ends.

The app (`AppPorts::sync`) starts the service in a normal start and passes it the link; a safe start never starts it,
so nothing is sent. The device sends over `EspHttpClient`'s worker task, under the name `read_default_device_name`
gives; the simulator talks to `demo::DemoSyncServer` as `SIBYL-SIM`.

## Settings → Server

The CONNECTIONS row `Server` shows the sync state's words and opens the Server page: Address (tap: type it), Status, the
notice (the server took the token back, or it refused records) and PAIR or UNPAIR (UNPAIR asks first). Both follow a
status change in place, so an open question stays. PAIR without an address asks for it first. The pairing page pairs on
the 6th digit; a wrong code, no server (SET ADDRESS appears in the header) or a failure is said under the boxes, and the
next digit starts again. The address page's SAVE is ready only for text `parse_server_address` takes; saving a
different address forgets the token. A page change runs from a posted job, and an answer for a page no longer shown is
dropped. The code and the token are never logged.

A pull's records show on HOME, ROUTINES, STATS and SETTINGS when it ends: the app takes `TrainingStore::on_changed`,
keeps one redraw job at a time and holds it while `SyncService::is_pulling`, so a pull is one redraw and no control
goes from under a finger. STATS and ROUTINES are built again only when what they show changed.

## The schedule

- A cycle 2 s after the link comes up (`kLinkUpDelayMs`), every 15 min (`kCycleEveryMs`) and at once on `sync_now`
  (which ends a backoff) or after a pairing.
- A check asked for during a cycle (the channel's after a 401) runs right after it, also when the cycle ended refused,
  journal full or paired.
- After a write of the device's own records (`TrainingStore::on_own_write`) the waiting count (`last_seq − acked_seq`,
  from the writer's cached values) is computed at once, and a cycle starts at once (`kOwnWritePushMs` 0; shared live
  state, SL6), unless one runs or a backoff is waited out. So a logged set or a `+1 MIN` reaches the server, and from it
  every other screen, without a wait. A write during a running cycle (its outbox read was before it) starts one more
  cycle right after that one ends.
- Every 30 s (`kOutboxCheckMs`) the count is computed again; records waiting and no cycle or backoff → a cycle.
- Offline: the next cycle after 30 s, 60 s, 120 s, 300 s, then 900 s (`get_retry_delay_ms`). Refused: after 15 min
  (`kRefusedRetryMs`). Journal full: the pull stops; the next cycle in 15 min, and a logged set still goes at the next
  outbox check. Not paired after a 401: nothing until a new pairing.
- Each request has a 60 s deadline (`kReplyDeadlineMs`); past it the attempt ends as no reply and a late reply is
  dropped. A busy journal (LOG writing) gets the same chunk or outbox read again after 1 s.

## The changes channel

GLOSSARY "Changes channel": one WebSocket from the server to each client that only says "changes up to N exist"; the
client then runs its normal pull. Nothing waits for it (D3), and with it down the schedule above carries on. The wire
rules are in `protocol/README.md`, "Changes channel".

**Server** (`server/src/api/stream.rs`, `server/src/slices/streams/`). `GET /api/v1/stream` takes a device's bearer token, or the
web app's cookie with an `Origin` that names the request's `Host`; a bad credential is refused before the upgrade. It
sends one `changes` message at open and one when the newest `change_no` rises, at most one per 200 ms. The number sits
in a `watch` channel, so a slow client gets only the latest and nothing queues. It pings every 30 s, closes a
connection silent for 75 s, and holds at most 64 streams. Revoking a device or ending a web session closes its streams
with 4401.

**Device** (`ChangesChannel` over a second `shared::EspWsClient`): `ws://<server address>/api/v1/stream?live=1` with
the device token as bearer, on its own task. It runs while the device is paired and the link is up; never in a safe
start.

- `?live=1`: the stream also carries `live` messages, the server's live session state (GLOSSARY "Live session state").
  `parse_live_message` reads one of at most 1 KiB (`kLiveMessageMaxBytes`) into a `session::LiveState` and hands it to
  `ChangesChannel::on_live`; it pulls nothing. `on_open_changed` says when the stream opens and ends.
- The confirmed change number: an acked push's reply carries the server's newest `change_no`; `SyncService` keeps it
  (`get_confirmed_change_no`) and tells `on_confirmed(change_no, is_outbox_empty)`. A `live` message stamped at or above
  it holds every write of the board's the server has. A database change resets it to 0.
- What the screens show (`app::ShownLiveState`, spec "Devices"): online (the stream open and a `live` message of the
  paired database in), the `live` state with the board's pending own writes on top (GLOSSARY "Pending own write"): its
  own records not acked yet, and those of acked pushes whose reply `change_no` is above the last `live` one, dropped
  when a `live` message reaches it (only while the stream is open: a reconnect keeps them until its first message).
  Each record counts in its newest version. A `live` message that comes while a push is in flight
  (`SyncService::is_pushing`) waits for that batch's reply (`on_push_ended`), so a write it already holds is not laid
  on top again, but 2 s at most from the hold's first message (`kMaxHoldMs`: a slow POST does not freeze the screen);
  one of a database the sync marks don't name yet (just paired, or the database changed) waits until they do
  (`SyncService::on_marks_written`). The form's set number counts the server's next set too, and LOG SET writes the
  number the form shows, so a set logged before the pull is not a second set 2.
  A pending `+1 MIN` adds to the shown rest; a pending own set later than the last set takes over last set, rest and
  next; an earlier one, an undo of another set or a variant write work `next` out again; an undo of the shown last set
  shows the board's own decision until confirmed. Offline (the stream down, or no `live` message yet): the board's own
  decision. The rest alarm, HOME (the pill, IN PROGRESS and the pill's tap) and the session screen (its readout is the
  shown rest) read it; `+1 MIN` names the shown rest's set and LOG SET joins the shown session when the routine matches
  (`app::find_join_session`). Every change of it redraws those three in a job of its own, also during a pull.

- Link up: a try after 1 s; a drop or a refusal: again after 1, 2, 4, 8, 16, then 30 s. Only a connection that stayed
  open 30 s starts these waits over, so a socket that opens and drops cannot hammer the server.
- A message's `change_no` above the pull cursor runs a cycle; during a cycle, one more after it, unless that cycle
  pulled as far. During the sync's backoff the notice is dropped: nothing starts, and the scheduled retry pulls anyway.
- A connection open for 30 s ends an offline backoff with a cycle at once (`end_offline_backoff`), so after an outage
  sync carries on within about a minute of the server's return, not at a retry up to 15 min later. Once per connection,
  so at most one extra cycle per 30 s; a refusal's backoff stays.
- A message never sets the clock: its `server_time_ms` is not used. The pull it triggers brings the server's time
  through the checks under "Server time".
- A 401 on the upgrade or a close 4401 stops it until the next pairing and runs a cycle, which reads the 401
  (NOT PAIRED). A token the sync sees rejected closes it too, as do unpairing and a new address; a message that still
  arrives then is ignored.
- Its two frame buffers are `EspWsClient`'s (4100 bytes each, in PSRAM).

**Web:** `web-app.md`, "Changes stream".

## Server time

Every reply of the server carries `X-Server-Time-Ms` (`protocol/README.md`). The web app keeps the median offset of its
last 5 replies (`server/web/src/model/serverClock.ts`, kept in the replica cache) and takes every time it logs or counts
against from it (`web-session.md`).

The device sets its clock from it. The order of sources is the workout server, SNTP, Home Assistant's `Date` header: a
source sets the clock when it is unknown, or at least 1 s off and no source above it set it in the last 3 hours. The
workout server's time is filtered (shared live state, SL4): of its last 5 samples, each carried on by the uptime, the
one with the lowest round trip is used, and it sets the clock when that round trip is at most 300 ms and the clock is at
least 50 ms off (`kServerSamplesKept`, `kMaxServerRoundTripMs`, `kMinServerOffsetMs` in `clock_service.cpp`); only slow
replies set nothing, and a new server database clears the samples. The session screen redraws the rest readout 15 ms
after its turn of the second (`session::get_rest_tick_ms`), as the web app does. The
sync hands the header on (`on_server_time` → `ClockService::apply_workout_server_time`, half the round trip added) from
a genuine reply only: an acked push or a pulled page of the known database, or a pairing while none is known. A reply
without the header changes nothing: SNTP carries on (D3).

The replies are not authenticated, so SNTP bounds the server:

- For 3 hours after an SNTP answer, a server time more than 5 minutes off it (the answer carried on by uptime) is
  refused and logged. A refused time is not recorded as a server set, so it keeps no other source out.
- An SNTP answer more than 5 minutes off the clock wins over a clock the server set.
- **Server proof** (GLOSSARY): after the database changes under a pairing, the server's time waits until one agrees
  within 5 minutes with an SNTP answer of the last 3 hours. The flag survives a restart. Pairing counts as the owner's
  confirmation (they typed the code): the database first seen after it is trusted. On a network without SNTP a changed
  database therefore gives no time until the owner pairs again; the clock runs on, and Home Assistant's `Date` header
  can still set it.

## The marks

`meta.json`'s acknowledged sequence number, database id and pull cursor (GLOSSARY "Sync marks"), written together
after each change, and before a push whose records came after the last marks write (so the record-id counter is on
flash before ids leave: `must_write_marks_before_push`). When that write fails the push still goes: the records leave
a flash that is failing to write (as a read-only journal still pushes). A failed write is logged and the marks stay in memory for the
run: the next start sends the same batch again, which the server keeps (`kept`) without a change.

## Rulings

- Task 7: the ack moves only on `acked`, or past one record on `skip_first`; a short ack or a `next` that doesn't
  move is a backoff, never a tight loop; the status word puts SYNC STOPPED (refused, journal full) before N WAITING.
- Task 9: sync runs at link up, soon after an append (1 s; final review) and every 15 min, not after every finished session (a set reaches
  the server minutes after it is logged; the 15 min pull brings the web app's sets). A read-only journal still pushes
  (it gets the sets off a failing flash; its ack can't be saved, so it resends each run). Home Assistant options
  (`PUT /api/v1/ha-options`) are not sent in plan 4.
- Task 9: a second database change in one cycle refuses (`db_id_unstable`): two servers answering at one address
  would otherwise resend the whole journal in a loop. Changes in a row across cycles wait `get_db_change_delay_ms`.
- Task 9: unpairing, a changed address and a new pairing end the running cycle and drop its replies, so a 401 or a
  `db_id` of the old token or server never rejects the new pairing or lands in the marks.
- Task 9: `on_status_changed` and `pair`'s answer always run from a posted job (they are called from LVGL events).

## Log lines

`sync: paired`, `sync: pairing refused`, `sync: no server`, `sync: pairing failed`, `sync: token not saved: <error>`,
`sync: outbox not read: <error>`, `sync: pushed <n>, acked <seq>, stored <s>, kept <k>`,
`sync: <n> ahead of the server's clock`, `sync: record <seq> refused: <code>`,
`sync: server database changed: sending everything again`, `sync: pulled <n>, stored <m>, cursor <next>`,
`sync: pulled record <id> not stored`, `sync: <n> pulled records not read`,
`sync: journal full: pulled records not stored`, `sync: marks not saved: <error>`,
`sync: unreachable (<error or status>), next in <s> s`, `sync: next in <s> s` (after a local fault: the outbox or
`sync: pulled records not stored: <error>`), `sync: token refused: not paired`, `sync: refused (<code>)`.
The channel's: `changes channel: open`, `changes channel: closed <code>`, `changes channel: refused <status>`,
`changes channel: bad message`.
No line holds a token, a pairing code, an `Authorization` header or a record's data. A code from the server is logged
only when it is 1 to 32 of `a-z 0-9 _`, else as `unknown_code` (the logbook keeps lines on flash: a server's newline or
long text must not forge or flood it); with no error body it is `status <n>`.

## Files

`firmware/components/sync/` (`model/sync_wire.h`, `model/server_address.h`, `model/sync_rules.h`,
`model/sync_status.h`, `model/changes_message.h`, `ui/sync_status_text.h`, `service/sync_service.h`,
`service/changes_channel.h`), `history/service/training_store.h`
(`store_pulled`), `ui/server_view.h`, `ui/server_page.h`, `model/pairing_entry.h`,
`app/src/ui/server_controller.{h,cpp}`, `journal/port/journal_writer.h` (outbox and marks jobs), `demo/demo_sync_server.h` (the server in
memory). Host tests: `tests/host/sync/` (`sync_service_test.cpp` on `tests/host/sync_test_support.h`),
`tests/host/demo/demo_sync_server_test.cpp`. Sim: `sim/scenarios/sim_scenarios_server.cpp`.

## Known limits

- The HTTP worker waits 2 s between two requests to one host (`shared/model/request_gap.h`), so a full resend of a
  large journal takes minutes (about 2 s per 50 records).
- The refused-record count lives for the run only; the log line names each refused seq.
- Plain HTTP: the device token crosses the home network unencrypted (TLS is a later plan).
- A reply is judged, and a batch encoded, on the main loop (only the request itself is on the HTTP worker): not yet
  measured on the board with real pages.
- A stuck pull cursor (the journal full or read-only) leaves it below the newest `change_no`, so every channel notice
  turns into a cycle.
- With a read-only journal and nothing to push, a device revoke shows late, not at once: such a cycle sends no
  request, so NOT PAIRED waits for the next push, or the next pull once the journal is writable again.
- The server's replies and channel messages are not authenticated; TLS, or an HMAC keyed by the pairing token, is a
  follow-up.
