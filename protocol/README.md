# protocol

The sync API between the device (and the web app) and the server `workoutd`. The contract is written here; the
JSON fixtures in `fixtures/` are read by the server's tests (`server/tests/protocol_fixtures.rs`) and by the
firmware's host tests, so the two sides can't drift apart. Design: `docs/superpowers/specs/2026-12-24-workout-app-design.md`
("Sync"). Rulings R5–R14 are from `docs/superpowers/plans/2026-12-24-server-core.md`.

## Conventions

JSON field names are `snake_case`. Times are integer milliseconds since the Unix epoch, UTC, named `*_ms`. Weights
are integer grams, named `*_g` (R6). Ids and writer ids are 32 lowercase hex characters (128 bits).

Every reply carries `X-Server-Time-Ms`, the server's Unix time in ms as the reply leaves (GLOSSARY "Server time").

## The record envelope (R5)

```json
{"id":"…","kind":"set","changed_at_ms":1797872520000,"approx":false,"writer":"d1d1…","seq":2,"hidden":false,"data":{…}}
```

All fields are required on push. `seq` is present on push and absent on pull; a pulled record adds `change_no`.
`hidden` is a record's delete: records are never removed (R7). The server stores `data` as opaque JSON and validates
only the envelope; unknown kinds are stored (R8).

`data` nests at most 16 levels (the device parses a pull page with cJSON's nesting limit of 32, the page's own levels
included; plan 5's web app keeps to it).

## Kinds and data fields

Fields the server reads are in bold; others pass through untouched.

| Kind | `data` fields |
| --- | --- |
| `exercise` | **`name`**, `short`, **`primary`** (muscle group key), **`secondary`** (keys), **`equipment`** (`dumbbell`, `barbell`, `bodyweight`, `machine`), **`dumbbells`** (optional positive integer, R45), `weight_g`, `sets`, `reps`, `rest_s`, `note`, `how` (optional: the how-to, text of at most 600 bytes of UTF-8, one step per line; absent reads as empty), `picture` (built-in slug or null), `picture_upload` (optional: a picture id from `POST /api/v1/pictures`, or null; see "Pictures"), `handle_id` (a `handle`'s id or null; written by the device) |
| `routine` | `name`, `short`, `type`, `note`, `items` (`{"exercise_id","sets","reps","rest_s"}` or `{"variant_block":true}`), `variants` (list of item lists; names are `short` + 1-based number) |
| `rotation` | `routine_ids` (in order) |
| `settings` | **`weekly_target`**, `remind_after_days`, `heads_up_days`, `session_gap_min`, `rest_alarm_stop_s` (how long a rest alarm runs before it stops on its own: 5, 10 or 30; another value, 0 included (the old Never, owner 2026-12-28), reads 10) |
| `session` | `routine_id` (or null), `variant` (1-based or null), `started_at_ms`, **`day`** (`YYYY-MM-DD`, the writer's local date when it started), `rest` (optional: `{"set_id","ends_at_ms"}`, when the rest after that set ends; written by boards from before `rest_change` and still read as `legacy` by the rest end rule, written by nothing now) |
| `set` | **`session_id`**, **`exercise_id`**, `set_no` (1-based), **`weight_g`**, **`reps`**, **`logged_at_ms`**, `corrects` (optional: the id of the set this one corrects) |
| `rest_change` | `session_id`, `set_id`, `add_ms` (one `+1 MIN`: 60000 from the screens; GLOSSARY "Rest change"). Insert-only: never changed after it is written, `hidden` aside. `set_id` alone decides which rest it moves. Since the shared live state release (spec `docs/superpowers/specs/2026-12-30-shared-live-state-design.md`) |
| `weight_chip` | `weight_g`, `count` (how many the owner has) |
| `handle` | `name`, `weight_g`, `count`, `is_default` |
| `ha_settings` | `media_player`, `presence_sensor`, `reference_light` (each `{"entity_id","name"}` or null); `media_control`, `media_volume` (the Playback control and Volume control: where play/pause, next and previous go, and where the volume bar sets the volume) each `{"entity_id","name"}` or null, null or absent (an older record) meaning the `media_player` (GLOSSARY "Media entities"; written after the seed's keys); `media_volume_level` (the Volume level, owner 2026-12-29: whose level the volume shows) `{"entity_id","name"}` or null, null or absent meaning the `media_volume`, and that empty too the `media_player` (what showed before it existed); `rest_alarm_speakers` (the Alarm speakers, where Speaker plays, every one at once; owner 2026-12-29): a list of `{"entity_id","name"}`, at most 8, none twice (entries without an id, an id again and those past 8 are left out on reading), empty meaning the `media_player`; absent or not a list (an older record): its single `rest_alarm_speaker` (`{"entity_id","name"}` or null) as a list of one (null: empty). Both are written, `rest_alarm_speaker` as the list's first entry (or null), so a board or web from before still plays on one of them; the list wins when both are there (an older writer that changes only `rest_alarm_speaker` is not supported: the board is flashed in the same deploy as the server, code review 2026-12-29); `reference_max_pct` (1–100; else read as 70), `notify_action` (`"notify.<service>"` or null), `auto_workout_music`, `ha_rest_alarm` (`"off"`, `"notify"`, `"speaker"`; else read as off; Speaker plays the `settings` record's `rest_alarm`, see "Rest alarm sounds"). An older record's `ha_rest_alarm_voice` (the Speaker spoke with a `tts` entity until 2026-12-28) is ignored and written back as it was |
| `trigger` | `label`, `entity_id`, `order`, `workout_music`; one record per button, its delete is `hidden`; of two marked `workout_music` the one changed last counts |

`weight_chip` is the wire name of a weight plate (GLOSSARY "Weight plate"; code and screens say `plate`). The kind, its
keys, the server's stored rows and the seed ids keep it, so devices and records from before the rename keep syncing.

Muscle group keys: `chest back shoulders biceps triceps forearms core quads hamstrings glutes calves traps`.

## The conflict rule (R9)

When two versions of one record meet, in order: the later `changed_at_ms` wins; on equal time an exact time beats an
approximate one (`approx` false beats true); on equal approximation the higher `writer` (string compare of the
lowercase hex, equal to numeric) wins; if all three are equal the stored version is kept.
`fixtures/conflicts.json` lists eight cases: every implementation of the rule must pass it.

## Writer rules

- A new journal gets a new writer id (random, 128 bits). The server has its own writer id too (R16).
- A writer's `seq` is its own counter, one per record version it writes, and only goes up.
- Per record, `changed_at_ms` strictly increases per writer: a second edit in the same millisecond is bumped to
  `previous + 1` (R9).
- Seed records and pulled records are never pushed (R17).
- No device is bound to a writer id: a token may push any writer's records (one owner on a LAN; R9 decides every
  version).
- `00000000000000000000000000000000` (`SEED_WRITER`) is reserved: a push with it is refused.

## Push: batch limits, ack, skew (R10–R12)

`POST /api/v1/sync` with `{"writer","sent_at_ms","records":[…]}`. A batch is 1–100 records (the device should send
≤ 50), the body ≤ 1 MiB, each `data` a JSON object ≤ 16 KiB serialized, every record's `writer` equals the batch's,
`seq` > 0 and strictly increasing. It is validated whole, then stored all or nothing in one transaction.

Checks run in this order and the first fault is returned:

1. the device token (401 `unauthorized`);
2. the body: not sent as JSON → 415 `not_json` (checked before the body is read); over 1 MiB → 413 `batch_too_large`;
   not JSON (400) or not the shape above, such as a missing field or a wrong type (422) → `bad_json`;
3. record count;
4. the batch writer is an id and not the seed writer;
5. each record by index: `id`, `kind`, `changed_at_ms`, `writer`, `seq`, seq order, `data` (object, size, depth);
6. the batch writer is not the server's own writer. This one comes after the records, so a batch with that writer and
   a bad record gets the record fault.

A **batch fault** (steps 3, 4 and 6) is `{"error":"<code>","detail":"<text>"}`:

| `error` | status | meaning |
| --- | --- | --- |
| `batch_too_large` | 413 | more than 100 records |
| `empty_batch` | 422 | no records |
| `bad_writer` | 422 | batch writer is not an id, or is the seed writer or the server's own writer (R43) |

A **record fault** (step 5) is always 422 `{"error":"invalid_record","detail":"<code>","index":N}` (`index` from 0):
match on `error` = `invalid_record`, and read the code from `detail`.

| code in `detail` | meaning |
| --- | --- |
| `bad_id` | record id is not 32 lowercase hex |
| `bad_kind` | kind is not `^[a-z_]{1,32}$` |
| `bad_time` | `changed_at_ms` < 0 |
| `writer_mismatch` | record writer differs from the batch's |
| `bad_seq` | `seq` missing or ≤ 0 |
| `seq_order` | `seq` not strictly increasing |
| `bad_data` | `data` is not an object |
| `data_too_large` | `data` over 16 KiB |
| `data_too_deep` | `data` nests more than 16 deep (an object or array is 1 + its deepest child) |

A device meeting a record fault: at index 0 it skips that record, keeps it in its journal and counts it as refused;
at index i > 0 it sends records `[0, i)` alone first.

Reply: `{"acked_seq","stored","kept","future","server_time_ms","db_id","change_no"}` (`change_no`: the server's newest change
number after the commit, since the shared live state release; the board's confirmed change number). `acked_seq` is the batch's highest `seq`
(every record is handled: stored, or lost the comparison and counted in `kept`). It is sent only after the commit.
`future` counts records with `changed_at_ms` > server now + 300000 (5 min); the server never rewrites a time, so the device
can warn about its clock. A batch may carry several versions of one record id; they apply in batch order (R50).

## Pull (R14)

`GET /api/v1/changes?since=N&limit=L&exclude_writer=W` → `{"records":[…+change_no],"next","more","db_id"}`. `limit` is 1–500
(default 200); rows are ordered by `change_no`; `next` is the last scanned `change_no` (excluded rows still advance
it), or `since` when none; `more` says rows beyond this page exist. `exclude_writer` drops rows whose current
version that writer wrote. `change_no` is bumped only when a stored column really changes (R13). Faults: 400 `bad_query` (a number that isn't one), then `bad_since`
(`since` < 0), `bad_limit` (outside 1–500), `bad_writer` (`exclude_writer` is not an id).

## Web writes (W6)

`POST /api/v1/records` (web auth) with `{"records":[{"id","kind","hidden","data","base_change_no"}]}`: the web app's
edits. A batch is 1–100 records, the body ≤ 1 MiB, each `data` a JSON object ≤ 16 KiB serialized that nests at most
16 deep (an object or array is 1 + its deepest child). It is validated whole, then stored all or nothing in one
transaction.

- `base_change_no` is the `change_no` the page read, 0 for a new record. When the stored record's `change_no` (0 when
  none is stored) differs, the batch is refused with 409 `stale` and that record's `index`, and nothing is stored: the
  page refreshes, keeps its draft and lets the user save again.
- A record's kind never changes: an id stored with another kind is 422 `invalid_record` `kind_mismatch`.
- The server writes each version itself: `writer` = its own writer id (R16), `approx` false, no `seq`,
  `changed_at_ms` = `max(now, stored.changed_at_ms + 1)`. So the edit the user saw and saved beats every version the
  server holds, even one stamped ahead by a wrong device clock ("the server never rewrites a time" is about pushed
  records; here the server makes the time). This is the conflict rule as it stands: a device version still unpushed
  when the web saves competes by its own time when it arrives. Made before the save, it loses (counted in `kept`) and
  the device takes the web version on its next pull; made after the save, it wins.
- **Repeated write:** a write whose kind, `hidden` and `data` equal the stored version's is answered with the stored
  version and writes nothing (no new `change_no`), whatever its `base_change_no`; it is checked before `stale`. So a
  write sent again after a lost reply is confirmed, and two tabs sending the same one store it once.
- A logged set's numbers never change in place (P1, W41): a **stored** `set` may change only `hidden` (its `data` must
  equal the stored `data`), and a stored `session` only `hidden`, `variant` and `rest` (`routine_id`, `started_at_ms`,
  `day` and every other key must equal); anything else is 422 `invalid_record` `logged_record`. A correction hides the
  old set and writes a new one with `corrects`.
- A **new** `set` (base 0) has a `weight_g` that is an integer 0–500000 and `reps` an integer 0–100, else 422
  `invalid_record` `bad_set`. Only web writes check this; a device push is never refused for it.
- **Content rules** (the records owner's, for web writes and the MCP endpoint's, never a device push): every string
  at any depth holds no control character (only `\n`, in an exercise's `how` and an exercise's or routine's `note`),
  and in an `exercise` or a `routine` no invisible one either (U+200B, U+200E, U+200F, U+202A–202E, U+2066–2069,
  U+2028, U+2029, U+FEFF; the joiners U+200C and U+200D are allowed), else 422 `invalid_record` `bad_text` (the web
  turns a tab or a line break in a one-line field into a space and drops the rest before it sends); an `exercise` has
  `name` text of 1–40 bytes with no white space at either end, `short` null or at most 5
  characters, `note` at most 160 bytes, `primary` null or a muscle group, `secondary` distinct muscle groups without
  `primary`, `equipment` one of the four, `dumbbells` null or 1–10, `weight_g` 0–500000, `sets` 1–10, `reps` 1–100,
  `rest_s` 0–600, `picture_upload` and `handle_id` null or 32 hex; a `routine` has `name` as an exercise's, `short` as
  above, `type` 1–32 bytes, `note` at most 160 bytes, `items` at most 50, each `{"exercise_id": <32 hex>, …}` with
  `sets`, `reps`, `rest_s` in those ranges when present, or `{"variant_block":true}` at most once, and `variants` at
  most 9 lists of at most 50 such exercise items, non-empty ones only with a block; a `rotation`'s `routine_ids` are
  at most 20 distinct 32-hex ids. Else 422 `invalid_record` `bad_value`. Both carry `field`, the top-level data key:
  `{"error":"invalid_record","detail":"bad_text","index":0,"field":"name"}`. A key whose value equals the stored
  version's is not checked (a record stored before these rules, or by the board, stays editable), a rule between
  two keys (`primary`/`secondary`, `items`/`variants`) runs when either changed, and an absent key is not checked.
  A new `rest_change` needs `session_id` and `set_id` as 32 lowercase hex and `add_ms` a whole number 1000–600000,
  each present, else `bad_value` with that `field`; on a stored one only changed keys are checked, as for every kind.
- Web writes reach the devices through the normal pull: a device's `exclude_writer` is its own writer, never the
  server's.

Reply: `{"records":[…+change_no],"db_id"}`, the stored versions in batch order, sent after the commit.

A stored version the web write cannot beat (only one at `changed_at_ms` = 2^63 − 1, from a device clock at the end
of time) is a 500 `internal` with nothing stored; unlike a `/sync` 500 a retry fails the same way.

Checks run in this order and the first fault is returned:

1. the web session (401 `unauthorized`; a device token is the wrong kind);
2. the body: not sent as JSON → 415 `not_json` (a `text/plain` or form body from another page on the same host stores
   nothing; checked before the body is read, so also when it is over 1 MiB); over 1 MiB → 413 `batch_too_large`; not
   JSON (400) or not the shape above (422) → `bad_json`;
3. record count: 0 → 422 `empty_batch`; more than 100 → 413 `batch_too_large`;
4. each record by index: `bad_id`, `bad_kind`, `bad_data`, `data_too_large`, `data_too_deep`, `bad_how`, `bad_set`,
   `bad_base`, `duplicate_id`, as 422 `{"error":"invalid_record","detail":"<code>","index":N}`;
5. the content rules, by index, against the stored version: 422 `invalid_record` `bad_text`, `bad_value` with
   `index` and `field`;
6. against the store, by index (a repeated write passes): 409 `{"error":"stale","detail":"the record changed since it was read","index":N}`;
   422 `invalid_record` `kind_mismatch`, then `logged_record`, with `index`.

| code in `detail` | meaning |
| --- | --- |
| `bad_id` | record id is not 32 lowercase hex |
| `bad_kind` | kind is not `^[a-z_]{1,32}$` |
| `bad_data` | `data` is not an object |
| `data_too_large` | `data` over 16 KiB |
| `data_too_deep` | `data` nests more than 16 deep |
| `bad_how` | an `exercise` whose `how` is present and is neither null nor text of at most 600 bytes of UTF-8 (only web writes check it; a device push is never refused for it) |
| `bad_set` | a new `set` (base 0) whose `weight_g` is not an integer 0–500000 or `reps` not an integer 0–100 |
| `bad_base` | `base_change_no` < 0 |
| `duplicate_id` | the id is earlier in the batch |
| `kind_mismatch` | the id is stored with another kind |
| `logged_record` | the id is a stored `set` or `rest_change` whose `data` would change, or a stored `session` whose `data` would change outside `variant` and `rest` |
| `bad_text` | a changed key's text holds a control character, or (exercise, routine) an invisible one (`field` names the key) |
| `bad_value` | a changed key is outside its content rule (`field` names the key) |

## MCP tokens

An MCP token is what an AI assistant sends to the MCP endpoint (`/mcp`, see "MCP endpoint"):
`Authorization: Bearer sibyl_mcp_<64 lower-case hex>`. It is made from a web session (`POST /api/v1/mcp-tokens`)
with a name the owner picks ("Claude Code"), shown in that reply only (the server keeps its SHA-256), listed without
it, and removed with `DELETE` (from any web session); a removed token keeps its row but opens nothing. A token
belongs to the account that made it: removing that account removes its tokens, and changing its password ends them
(as it ends the account's other web sessions). At most 20 are live. An MCP token opens no `/api/v1` route (device
and "either" routes take only a 64-hex device token; web routes only the cookie), and `/mcp` takes nothing else: not
the cookie, not a device token.

## Pictures

`POST /api/v1/pictures` (web auth) takes a picture's bytes as they are, `Content-Type: image/jpeg`, at most 262144
bytes; all pictures together are at most 67108864 bytes. The picture id is the first 32 hex characters of the SHA-256
of the bytes, so the same bytes are stored once: 201 `{"picture_id"}` when new, 200 when already stored. Pictures are
never deleted, and backups carry them.

Checks run in this order and the first fault is returned: the web session (401 `unauthorized`); the type (415
`not_jpeg`, checked before the body is read, so another page's form stores nothing); over 262144 bytes → 413
`too_large`; not starting `FF D8 FF` or not ending `FF D9` → 422 `bad_picture`; a new picture that would pass the
total → 507 `pictures_full`.

`GET /api/v1/pictures/{id}` (either auth) → the bytes, `image/jpeg`, `Cache-Control: private, max-age=31536000,
immutable`, `X-Content-Type-Options: nosniff`; 404 `not_found` (also for an id that is not 32 lowercase hex).

An exercise names its uploaded picture in `picture_upload`; `picture` stays the built-in slug, the only one the board
reads.

## Deploy order: rest changes and the live state

Server and web first, then flash the board, in one sitting. Until the board is flashed it ignores `rest_change`
(stored as an unknown kind) and asks for no `live` message, so it does not see `+1 MIN` from the web; its own
`+1 MIN` writes the session's `rest`, which the rest end rule still reads. A web tab opened before the update sees
neither until it is reloaded.

## Database id

`db_id`, in both the `/sync` and the `/changes` reply, is the database's random id (32 hex); every backup copy gets a
new one. A device that sees another id than the one it synced with sets its ack and its pull cursor to 0, sends its
whole journal again and pulls from 0. An empty or missing `db_id` (a server before plan 4) changes nothing.

## Seed data (R17, R18)

`seed.json` is `{"records":[…]}`: 23 records, the single source for the server and the firmware: 15 `exercise` (slug
= its picture key), `routine` `routine-a` and `routine-b`, `rotation` `main`, `settings` `main`, `handle` `default`
("Dumbbell handle", 1250 g, two, the default), `weight_chip` `2.5` (2.5 kg × 4) and `0.5` (0.5 kg × 8), `ha_settings`
`main` (nothing chosen, reference max 70, auto workout music off). An id is
the first 32 hex characters of SHA-256 of `sibyl-seed/<kind>/<slug>`; `writer` is `SEED_WRITER` (32 zeros),
`changed_at_ms` the record's **seed revision**, `approx` false, `hidden` false, no `seq`. The server applies it on
every start, by the conflict rule: a seed version (a time of 0 or a few milliseconds, the seed writer) loses to any
edit or hide, so nothing comes back, and a record added to the seed later reaches an existing database. A seed
record that changes keeps its id and gets the next revision (`changed_at_ms` + 1): the new version then beats the
older seed version in every database and on every device (the server bumps its change number, so devices pull it),
and still loses to any real edit or hide. A change under the same revision would be a full tie and reach no database
that already holds the record, so never change a seed record without raising its revision. Revisions so far: every
record 0; the 15 exercises 1 (2026-12-25: they gained `how`, `docs/superpowers/specs/2026-12-25-exercise-how-design.md`).
A device stores seed records as pulled records, never in its outbox, so any real edit (later time) wins.

**Deploy order for a seed revision:** rebuild and restart the server before the board is flashed, or with it. A
board flashed first shows its built-in new revision, while the old server still holds the older one; a web edit of a
seeded record in that window is a real edit without the new fields, beats the new revision everywhere, and the record
never gets them (for the 2026-12-25 revision: that exercise's steps would have to be pasted back).

Exercises have `weight_g` 0 (the first set fixes the carried weight), `rest_s` 90
and `sets` × `reps` from the mockups, `note` empty and `how` written for each (3 to 5 numbered steps, ASCII); routines are type `full_body` with one `{"variant_block":true}` item (Routine
A at the end, Routine B after the shoulder press).

## Endpoints

| Endpoint | Auth | Request → reply | Errors (besides those under "Errors") |
| --- | --- | --- | --- |
| `GET /api/v1/health` | none | → `{"ok":true,"name":"SIBYL SYSTEM OS","version":"0.1.0"}` | |
| `GET /api/v1/setup` | none | → `{"needs_setup":bool}` | |
| `POST /api/v1/setup` | none | `{"username","password","setup_token"}` → 201 `{"username","expires_at_ms"}` + cookie; ends the session of a cookie sent with it | in this order: 409 `already_set_up`; 401 `bad_setup_token` (missing or wrong); 422 `bad_username`, `bad_password` |
| `POST /api/v1/login` | none | `{"username","password"}` → 200 `{"username","expires_at_ms"}` + cookie; ends the session of a cookie sent with it | 429 `rate_limited`; 401 `bad_login` |
| `POST /api/v1/logout` | none | → 204 + expired cookie, with or without a session | |
| `GET /api/v1/me` | web | → `{"username","expires_at_ms"}` | |
| `GET /api/v1/accounts` | web | → `{"accounts":["guest","owner"]}` | |
| `POST /api/v1/accounts` | web | `{"username","password"}` → 201 `{"username"}` | 422 `bad_username`, `bad_password`; 409 `username_taken` |
| `POST /api/v1/password` | web | `{"current_password","new_password"}` → 204; ends the account's other sessions | in this order: 429 `rate_limited` (the login's limiter); 401 `bad_login` (wrong current password); 422 `bad_password` (the new one) |
| `DELETE /api/v1/accounts/{username}` | web | → 204; ends its sessions (and so their pairing codes); paired devices stay | 409 `cannot_remove_self`; 404 `not_found` |
| `POST /api/v1/pairing-codes` | web | → 201 `{"code":"042917","expires_at_ms"}`; the code is good only while the session that asked for it is (logout, password change from another session or removal of the account end it) | |
| `POST /api/v1/pair` | none | `{"code","name"}` → 201 `{"token","device_id"}` | in this order: 422 `bad_name` (not 1–64 characters; the code is not tried); 401 `bad_code` (wrong, expired, used, its session ended, or none; the 5th wrong one voids the code) |
| `GET /api/v1/device` | device | → `{"device_id","name"}` (the device checks it is still paired) | |
| `GET /api/v1/devices` | web | → `{"devices":[{"id","name","created_at_ms","last_seen_ms","revoked"}]}` | |
| `DELETE /api/v1/devices/{id}` | web | → 204 (also when already revoked) | 404 `not_found` |
| `GET /api/v1/mcp-tokens` | web | → `{"tokens":[{"id","name","created_by","created_at_ms","last_used_ms"}]}` (live tokens, oldest first, `created_by` the user name that made it; never the token itself) | |
| `POST /api/v1/mcp-tokens` | web | `{"name"}`, body ≤ 4 KiB → 201 `{"id","name","token","created_at_ms"}`, `Cache-Control: no-store`; see "MCP tokens" | 422 `bad_name` (not 1–64 characters after trimming, or a control character); 409 `name_taken` (a live token has this name, exactly after trimming); 409 `too_many_tokens` (20 live) |
| `DELETE /api/v1/mcp-tokens/{id}` | web | → 204 (also when already removed); the token opens nothing from then on | 404 `not_found` |
| `POST /api/v1/sync` | device | `{"writer","sent_at_ms","records":[…]}` → `{"acked_seq","stored","kept","future","server_time_ms","db_id"}` | see "Push" |
| `GET /api/v1/changes?since&limit&exclude_writer` | either | → `{"records":[…+change_no],"next","more","db_id"}` | 400 `bad_since`, `bad_limit`, `bad_writer`; see "Pull" |
| `GET /api/v1/stream` (WebSocket upgrade) | either | → 101, then server messages; see "Changes channel" | before the upgrade: 401 `unauthorized`; 403 `bad_origin` (web); 400 or 426 `not_websocket`; 503 `busy` |
| `POST /api/v1/records` | web | `{"records":[{"id","kind","hidden","data","base_change_no"}]}` → `{"records":[…+change_no],"db_id"}` | see "Web writes" |
| `POST /api/v1/pictures` | web | `image/jpeg` bytes, ≤ 256 KiB → 201 (new) or 200 (known) `{"picture_id"}` | 415 `not_jpeg`; 413 `too_large`; 422 `bad_picture`; 507 `pictures_full`; see "Pictures" |
| `GET /api/v1/pictures/{id}` | either | → the picture, `image/jpeg` | 404 `not_found` |
| `PUT /api/v1/ha-options` | device | a JSON object, body ≤ 256 KiB → 204 | 413 `too_large`; 422 `bad_options` (JSON, but not an object) |
| `GET /api/v1/ha-options` | either | → `{"options":{…},"updated_at_ms"}` (`{"options":null,"updated_at_ms":null}` before the first PUT) | |
| `GET /api/v1/ha` | web | → `{"status","url","username","from_env":bool,"env_login":bool,"env_username","env_login_blocked":bool,"env_error":<code>\|null}`; see "Home Assistant login" | |
| `POST /api/v1/ha/login` | web | `{"url","username","password"}`, body ≤ 4 KiB → `{"result":"logged_in"}` or `{"result":"two_factor"}` | 422 `bad_url`; 401 `wrong_login`; 403 `user_not_allowed`; 503 `ha_unreachable`; 502 `tls_untrusted`, `ha_refused`; 409 `login_running`, `env_login`; 410 `login_expired`; 500 `save_failed` |
| `POST /api/v1/ha/login/code` | web | `{"code"}`, body ≤ 4 KiB → `{"result":"logged_in"}` | 401 `wrong_code` and 503 `ha_unreachable` (may try again); 410 `login_expired`; 409 `login_running`; 502 and 500 as the login |
| `DELETE /api/v1/ha/session` | web | → 204: erases the session file, then revokes its refresh token at Home Assistant (best effort); also 204 when logged out; with the env login set, the env login then runs again | 409 `env_login` (the env login is the one in use); 500 `erase_failed` |
| `POST /api/v1/ha/retry` | web | no body → `{"result":"tried"\|"running"\|"nothing"}` once the attempt ended (up to 15 s); see "Home Assistant login", TRY AGAIN | 401 `unauthorized` (also when the session ended meanwhile) |
| `GET /api/v1/ha/options?kind&refresh` | web | `kind` = `media_player`, `light`, `presence`, `action` or `notify`; `refresh=1` fetches again → `{"options":[{"entity_id","name","state"}],"fetched_at_ms"}`; see "Home Assistant options and actions" | 400 `bad_kind`; 409 `ha_logged_out`; 503 `ha_unreachable`; 502 `ha_refused`; 401 `unauthorized` (the session ended meanwhile) |
| `POST /api/v1/ha/actions` | web | `{"action":"media","entity_id","command","volume_pct"}` or `{"action":"trigger","entity_id"}`, body ≤ 4 KiB → 204; see "Home Assistant options and actions" | 422 `not_allowed`, `bad_action`, `bad_json`; 409 `ha_logged_out`; 503 `ha_unreachable`; 502 `ha_refused`; 401 `unauthorized` (the session ended meanwhile) |
| `POST /api/v1/ha/rest-alarm-test` | web | `{"entity_ids","sound","seconds"}` (an older `{"entity_id",…}`: a list of one), body ≤ 4 KiB → 204; SEND TEST of the Speaker rest alarm, see "Home Assistant options and actions" | 422 `not_allowed`, `bad_action`, `bad_json`; 409 `no_public_url`; 429 `rate_limited`; 409 `ha_logged_out`; 503 `ha_unreachable`; 502 `ha_refused`; 401 `unauthorized` |
| `POST /api/v1/ha/rest-alarm-test/stop` | web | `{"entity_ids"}`, body ≤ 4 KiB → 204; STOP TEST (GLOSSARY "Stop test"), see "Home Assistant options and actions" | 422 `not_allowed`, `bad_json`; 409 `ha_logged_out`; 503 `ha_unreachable`; 502 `ha_refused`; 401 `unauthorized` |
| `GET /api/v1/sounds/{sound}/{seconds}.wav` (and HEAD) | none | → the rest alarm sound ringing that long, `audio/wav`; see "Rest alarm sounds" | 404 `not_found` |
| `GET /api/v1/stats/training-days?range&today` | either | see "Stats replies" | 400 `bad_range`, `bad_today` |
| `GET /api/v1/stats/muscle-groups?range&today` | either | see "Stats replies" | 400 `bad_range`, `bad_today` |
| `GET /api/v1/stats/exercises?range&today` | either | see "Stats replies" | 400 `bad_range`, `bad_today` |
| `GET /api/v1/stats/exercises/{id}?range&today` | either | see "Stats replies" | 400 `bad_range`, `bad_today`; 404 `not_found` |

`expires_at_ms` in the replies of `/setup`, `/login` and `/me` is when the web session ends (Unix ms), fixed at login.

Device auth is `Authorization: Bearer <64 hex>`; web auth is the cookie `sibyl_session` (R23, 30 days). On an
"either" route a request with an `Authorization` header is judged as a device only, never by its cookie.

The setup token: the server prints it at each start while no account exists (`setup token: …`), or takes env
`WORKOUTD_SETUP_TOKEN` (at least 16 characters); it is void once an account exists.

### Home Assistant login

The server's own Home Assistant login, for the web app (GLOSSARY "Web Home Assistant login"). Its tokens stay in the
server's session file, never in a reply; the password is sent to Home Assistant and dropped.

- **Status** (`GET /api/v1/ha`): `status` is a GLOSSARY "Home Assistant status" (`logged_out`, `connecting`,
  `connected`, `unreachable`); `url` and `username` are the session's (else the env login's, else `null`).
  `from_env` is true while the login in use comes from the server's settings (`WORKOUTD_HA_URL`, `WORKOUTD_HA_USERNAME`,
  `WORKOUTD_HA_PASSWORD`); `env_login` is true while those are set, `env_username` is their user (else `null`). `env_login_blocked` is true while the env login's refusal is
  one only the settings fix (it is not run again until a restart); it carries no detail, so it shows also while a web
  login is in use: that web login's LOG OUT then leaves the server logged out. A web login wins over the env login: logged in on
  the web with the env login set, `from_env` is false and `env_login` true, also after a restart; LOG OUT of it (or its
  revocation) goes back to the env login, except after an env login refusal only the settings fix (any `env_error`
  that TRY AGAIN doesn't rerun): that login is not sent again until a restart, and `logged_out` shows with its
  `env_error`. The session file says which login made it (`made_by`). `env_error` is why the env login
  failed (`null` while a web login is in use): an error code below, or `two_factor` (Home
  Assistant asked for a code, which the env login can't type). A refusal is not tried again until the server
  restarts or TRY AGAIN; `ha_unreachable` is retried (1 s, 2, 4 … 30 s) and shows meanwhile. An env login's session file of another Home
  Assistant or user is erased (its refresh token revoked) before the env login runs (a web login's never is; the env
  login doesn't run while one is saved, and its tokens are revoked unsaved if one was saved while it ran), so a refused env login leaves
  `logged_out`. An env URL that doesn't normalise shows as `url` `null` with `env_error` `bad_url`. With only one or
  two of the three set there is no env login; the server logs one startup line naming the missing ones
  (`home assistant: env login incomplete; ignored (missing: url, username, secret)`, `secret` for
  `WORKOUTD_HA_PASSWORD`).
- **Connection** (the server's connection task; nothing on the device depends on it): `status` is the task's. It
  connects at server start when a session file exists and after every login; a logout stops it (`logged_out`).
  The access token goes in the WebSocket `auth` message, never in a URL. It subscribes only to the `ha_settings`
  record's `media_player.entity_id` (none while the record is absent or hidden, the player null or `""`, or the id
  not `media_player.<[a-z0-9_]+>` of at most 255 bytes) and, in the same subscription, its `media_volume.entity_id`
  and `media_volume_level.entity_id` when another entity of the same form (a refused one is left out), and its
  `reference_light.entity_id` when a `light.<[a-z0-9_]+>` (the web's relative brightness; watched with or without a
  player; a light's `ha_state` carries `brightness` and `supported_color_modes`), re-read on every record change. The token is refreshed 60 s
  before it expires, before a connect with a stale one, after the first `auth_invalid` and on a REST 401 (one
  refresh, then one retry); the scheduled refresh is never less than 30 s after the last one. A refresh answered
  `invalid_grant` or `access_denied` erases the session file (`logged_out`; with the env login set, that login runs
  once more, also after a web login); any other failure, a proxy's HTML 403 included, keeps the file (`unreachable`) and is tried again
  after the backoff: 1 s, doubling, capped at 30 s, reset by a successful connect. A ping every 30 s; no pong within
  10 s drops the socket, and a dropped socket is opened again after 1 s and subscribed again. A call or a fetch
  answers at once unless connected, never waits more than 10 s, and is dropped unsent when its caller gave up.
- **TRY AGAIN** (`POST /api/v1/ha/retry`, web session only, checked again just before anything is sent and before
  the reply): tries to reach Home Assistant now, its backoff reset. The env login runs at once: its backoff after
  `ha_unreachable` is cut short, and after `ha_refused` or `save_failed` it runs once more. Any other `env_error` (`wrong_login`,
  `user_not_allowed`, `two_factor`, `bad_url`, `tls_untrusted`) needs the server's settings changed: `nothing`, no
  login sent (a known-bad login sent again only brings Home Assistant's IP ban nearer). With a session file and `unreachable`, the connection task connects at once (a parked
  task too). `result` `tried`: an attempt started; `running`: one was already on its way, nothing more started;
  `nothing`: nothing to try (connected, or logged out with no env login). The reply comes once that attempt ended,
  or after 15 s; the page then reads the status. At most one attempt starts per 5 s: a second TRY AGAIN within them
  waits out the rest (so it can't hammer Home Assistant toward an IP ban); while one is waiting or at work, another is
  `running`.
- **Login:** `url` is normalised as on the device (a bare host gets `http://` and `:8123`); a login in the address
  (`user:pass@host`, an empty one such as `@host` too), an empty port (`host:`), no host, a query, a fragment or a
  backslash is `bad_url`. So is an address Home Assistant can't be at (`detail` "this address isn't allowed …"):
  loopback (127.0.0.0/8, `::1`), link-local (169.254.0.0/16, `fe80::/10`), unspecified (0.0.0.0/8, `::`),
  multicast (224.0.0.0/4, `ff00::/8`) and broadcast (255.255.255.255), their IPv4-mapped forms (`::ffff:127.0.0.1`)
  too, every IPv4-compatible address (`::/96`) and a NAT64 one (`64:ff9b::/96`) of a refused IPv4 address. LAN
  (10/8, 172.16/12, 192.168/16, `fc00::/7`) and public addresses are allowed. A name is checked after DNS (any
  refused address refuses it) and every request and the WebSocket go only to an address that was checked; the
  env login treats it as any other `bad_url` (not retried). A session file saved at a refused literal address counts
  as none (`logged_out`; nothing is sent there, its refresh token isn't revoked); a session whose name resolves to a
  refused address makes the connection task stop at `unreachable`, not retried until the next login (a REST request
  refused that way is `ha_refused`, `detail` `address not allowed`). No Home Assistant request goes through an HTTP
  proxy. One login at a time: it belongs to the web session that started it and waits 5 min for its
  code; a new login from the same web session replaces it, one from another session is `login_running`, unless that
  session has ended. A web session that ends while Home Assistant answers gets 401 `unauthorized` and nothing is saved
  (the new tokens are revoked). A login that replaces a saved one revokes the old refresh token. `password` and `code`
  must be JSON strings; any other type is 422 `bad_json` without the value. Every Home Assistant request has a 10 s
  timeout and follows no redirect.
- **Codes:** `wrong_login` (Home Assistant's `invalid_auth`), `user_not_allowed` (`user_not_allowed`, `not_allowed`),
  `wrong_code` (`invalid_code`; the code may be sent again, as after `ha_unreachable` on the code step), `login_expired` (no login waiting for a code from this web session, older than
  5 min, or Home Assistant forgot the flow), `login_running` (another web session's login started less than 5
  min ago, or this one's code is on its way), `ha_unreachable` (DNS, connect, timeout, or a proxy's 502/503/504), `tls_untrusted` (the
  certificate), `ha_refused` (anything else; `detail` is Home Assistant's reason or `HTTP <status>`), `env_login`
  (LOG OUT while the env login is the one in use: only a web login can be logged out of), `save_failed` (logged in,
  but the session file couldn't be written: "Login not saved. Try again"), `erase_failed` (the refresh token was revoked
  all the same, but the session file couldn't be erased: "Logged out. The saved login couldn't be erased").

### Home Assistant options and actions

Through the server's own login (above), for the web app's pickers and its media bar and trigger buttons.

- **Options** (`GET /api/v1/ha/options`): the picker list of one `kind`, sorted by `name` (case ignored), then
  `entity_id`. `name` is the entity's `friendly_name`, else its entity id. Every kind but `notify` comes from
  Home Assistant's `/api/states`:
  - `media_player`: `media_player.*`; `light`: `light.*` (`tts` listed the Speaker rest alarm's voice until
    2026-12-28: now 400 `bad_kind`);
  - `presence`: `binary_sensor.*` whose `device_class` is `occupancy`, `presence` or `motion`;
  - `action`: `script.*`, `scene.*`, `automation.*`, `button.*`, `input_button.*` (what a trigger button runs).
  `notify` comes from `/api/services`: each service of the `notify` domain as `notify.<service>`, `name` the service,
  `state` `null`. An entity id that isn't `<domain>.<object id>` (both `[a-z0-9_]+`, at most 255 bytes) is left out.
  The two lists are cached 60 s by the server's clock (`fetched_at_ms` is when the list was fetched), per login: a
  logout or another login never sees the old lists. `refresh=1` fetches again, unless the last fetch is less than
  5 s old; requests that miss at once share one fetch, and a fetch that failed (or ran past 10 s) is the answer for
  5 s. Every request ends within 10 s. Only while connected: logged out is `ha_logged_out` and connecting or
  unreachable is `ha_unreachable`, even with a list cached. The web session is checked again before the reply: one
  that ended meanwhile gets 401 `unauthorized`.
- **Actions** (`POST /api/v1/ha/actions`): exactly these service calls, nothing else:

  | Body | Entity | Service | Data |
  | --- | --- | --- | --- |
  | `"action":"media"`, `"command":"play_pause"` | `media_player.*` | `media_player.media_play_pause` | |
  | `"command":"next"` | `media_player.*` | `media_player.media_next_track` | |
  | `"command":"previous"` | `media_player.*` | `media_player.media_previous_track` | |
  | `"command":"volume"`, `"volume_pct"` 0–100 | `media_player.*` | `media_player.volume_set` | `volume_level` = `volume_pct` / 100 |
  | `"action":"trigger"` | `script.*` / `scene.*` | `script.turn_on` / `scene.turn_on` | |
  | `"action":"trigger"` | `automation.*` | `automation.trigger` | |
  | `"action":"trigger"` | `button.*` / `input_button.*` | `button.press` / `input_button.press` | |

  `volume_pct` is read only for `volume` (any value is ignored for the other commands). Any other entity, or an
  entity id not of the form above, is 422 `not_allowed` (checked first, and never logged). `volume` without a
  `volume_pct` that is an integer 0–100 is 422 `bad_action`; an unknown `action` or `command`, or a missing field, is
  422 `bad_json`. The web session is checked again just before the call is sent (it can wait behind another request):
  one that ended meanwhile sends nothing and gets 401 `unauthorized`.
- **Rest alarm test** (`POST /api/v1/ha/rest-alarm-test`, the web's SEND TEST; `entity_ids` the Alarm speakers, else
  the media player): `{"entity_ids": ["media_player.…", …],
  "sound": "chime"|"pulse"|"bell"|"triple_beep", "seconds": 1–30}` (1 to 8 ids, none twice, else 422 `bad_json`; the
  list wins, an older body's single `"entity_id"` is a list of one) becomes exactly one `media_player.play_media` naming them all (`entity_id` a list) with
  `media_content_id` `<WORKOUTD_PUBLIC_URL>/api/v1/sounds/<sound>/<seconds>.wav`, `media_content_type` `music`,
  `announce` true: the same call the device makes at a rest's end. The base is the server's own setting, checked at
  start (http or https, not loopback, unspecified or `localhost`, nothing after the port), never the request's
  `Host`; the sound is one of the four fixed names, the seconds a number. No `WORKOUTD_PUBLIC_URL`: 409
  `no_public_url`. Another entity is 422 `not_allowed`; another sound or length 422 `bad_action`. At most one per 3 s
  by the server's clock, whoever asks (429 `rate_limited`). The session is checked again before the call.
- **Rest alarm test stop** (`POST /api/v1/ha/rest-alarm-test/stop`, the web's STOP TEST; owner 2026-12-29: "Allow to
  also stop the send test while it is still running"): `{"entity_ids": ["media_player.…", …]}` (1 to 8, as the test's)
  becomes exactly one `media_player.media_stop` naming them all, whatever they play (the owner asked to stop). An id
  not of the form above is 422 `not_allowed`; none, more than 8, one twice or not a list 422 `bad_json`. No rate limit (a stop
  is never louder). The session is checked again before the call.
- **Codes** (all four routes): `ha_logged_out` (409: no Home Assistant login on the server), `ha_unreachable` (503: not
  connected yet, Home Assistant away, or no answer within 10 s), `ha_refused` (502: Home Assistant answered with an
  error; `detail` is the HTTP status' short reason, never its body). A device token gets 401 `unauthorized`.

### Changes channel

`GET /api/v1/stream`, upgraded to a WebSocket, only says "changes up to N exist"; the client then pulls as usual.

- **Auth:** a device sends `Authorization: Bearer <device token>` on the upgrade, never in the URL. The web app sends
  its cookie, and `Origin` must name the request's own `Host`, else 403 `bad_origin`.
- **Server → client** (text, ≤ 256 bytes): `{"type":"changes","change_no":N,"server_time_ms":T}` at open and whenever
  the newest `change_no` rises. A slow client gets only the latest; at most one message per 200 ms.
- **Home Assistant, web streams only** (a device's stream never gets these):
  - `{"type":"ha_status","status"}` (a GLOSSARY "Home Assistant status") whenever the server's connection changes;
  - `{"type":"ha_state","entity_id","state","attributes":{…}}` whenever a watched entity (`ha_settings`'
    `media_player`, and its `media_volume` when another) really changes, and never for another entity, whatever Home
    Assistant sends; `attributes` holds
    only `media_title`, `media_artist`, `media_duration`, `media_position`, `media_position_updated_at` and
    `volume_level`. Text, at most 1 KiB: a string value is cut to 256 bytes on a character boundary (shorter if
    escapes would still pass 1 KiB).
  - A web stream opens with the current `ha_status`, then each watched entity's current `ha_state` that is known
    (connected, and still watched), before its first `changes`. A stream that falls more than 64 events behind gets
    the current `ha_status` and `ha_state`s again instead of what it missed, then only what comes after. A state
    names its `entity_id`: one of an entity no longer chosen is stale. These are sent as they come, outside the
    200 ms gap.
- **Live session state, streams opened with `?live=1` only** (`GET /api/v1/stream?live=1`, web or device; GLOSSARY
  "Live session state"): `{"type":"live","db_id","change_no":N,"server_time_ms":T,"session":null|{…}}`, where
  `session` is `{"id","twins":[…],"routine_id","variant","started_at_ms","ends_at_ms","last_set":{"id","exercise_id",
  "logged_at_ms"},"rest":null|{"set_id","ends_at_ms","total_ms"},"next":null|{"exercise_id","set_no"}}` (ids 32 hex,
  times ms, `variant` 1-based or null; `twins` at most 8, the most recently started, ascending). `change_no` is the
  newest change number of the records it was decided from; one is published for every new change number, even when
  no field moved. Sent at open (once the server's first load has ended; nothing before it) and then for every newer
  state, the latest only, at least 200 ms apart on one stream (the first after a quiet spell at once); at most 1 KiB.
  The rules (L1–L7) and their cases: `fixtures/live-state.json`. Board pushes are never content-checked, so the
  decision reads numbers within the records rules' ranges: `rest_s` 0–600, a rest change's `add_ms` 1000–600000, a
  session's `variant` 1–9 (else none), its `routine_id` only as 32 hex (else none); every sum saturates. A state whose
  message would pass 1 KiB drops its oldest twins, then its session. A stream without `?live=1` never gets one.
- **Client → server:** nothing. A message over 1 KiB closes with 1009.
- **Liveness:** the server pings every 30 s and closes a connection silent for 75 s.
- **Ends:** code 4401 when the device is revoked, or the web session ends (logout, a new login over its cookie, a
  password change from another session, removal of the account, expiry: seen before each message and at each ping).
  At most 64 streams; more get 503 `busy`.

### Errors

Every error body is `{"error":"<code>","detail":"<text>"}` (R28), plus `"index"` for a record fault (see "Push" and
`fixtures/error-invalid-record.json`). `detail` is text for people, except in a record fault, where it is the code.
Auth is checked before the query and the body.

| Status | `error` | When |
| --- | --- | --- |
| 401 | `unauthorized` | credential missing, unknown, expired or revoked, or the wrong kind |
| 400 | `bad_query` | the query string doesn't parse (such as `since=abc`) |
| 400 | `bad_json` | the body is not JSON |
| 422 | `bad_json` | the body is JSON of the wrong shape (a missing field, a wrong type) |
| 415 | `not_json` | a JSON body route without a JSON `Content-Type` |
| 415 | `not_jpeg` | `POST /pictures` without `Content-Type: image/jpeg` |
| 422 | `bad_picture` | `POST /pictures`: the body is not a JPEG |
| 507 | `pictures_full` | `POST /pictures`: stored pictures and this one would pass 64 MiB |
| 413 | `too_large` | body over the route's limit: 4 KiB for `POST` `/setup`, `/login`, `/accounts`, `/password`, `/ha/login`, `/ha/login/code`, `/ha/actions`; 256 KiB for `PUT /ha-options` and `POST /pictures`; 2 MiB for `/pair` |
| 413 | `batch_too_large` | `/sync` and `/records` only: body over 1 MiB or more than 100 records |
| 405 | `method_not_allowed` | a known path with the wrong method |
| 404 | `not_found` | unknown `/api` path, a non-`GET` of any other path, or no such thing |
| 503 | `busy` | a route that checks or sets a password waited 5 s for its turn to hash; try again |
| 500 | `internal` | the server failed; safe to retry a `/sync` batch |

A known path with the wrong method answers 405 `method_not_allowed`. A `GET` outside `/api` serves the web page,
but `/.well-known/…`, which answers JSON 404 `not_found` (an MCP client's OAuth discovery gets a plain "not found").

### Stats replies

Query for all four: `range` = `4w`, `12w` (default), `6m` (26 weeks), `1y` (52 weeks) or `all` (from the week of the
first training day, at most 520 weeks ending with the current week; older sessions are outside the range); unknown → 400 `bad_range`. `today` = `YYYY-MM-DD` (default: the server's UTC date); bad → 400
`bad_today`. Weeks start on Monday and the range ends with the current week; days are the writer's local dates.
A set counts when it is not hidden, its `weight_g` and `reps` are integers, its session exists and its exercise is one
the device can read (`name` a string, `primary` a group key, `secondary` absent or a list of group keys, `equipment` one
of its four values);
a hidden session counts again if one of its sets changed after it (R22).
`volume_g` in `muscle-groups` and `session_id` in `exercises/{id}` were added later; the additions change no other key, so
older clients ignore them.

- `training-days`: `{"range":"12w","target":2,"weeks":[{"start":"2026-10-05","count":0,"fulfilled":false,"days":[]}]}`;
  one entry per week, oldest first, `count` = distinct training days, `fulfilled` = `count >= target`.
- `muscle-groups`: `{"range","weeks":[{"start","groups":{"chest":{"main":3,"helping":0,"volume_g":1440000}}}]}`; only non-zero groups,
  only the 12 group keys; `main` counts sets whose exercise's `primary` is the group, `helping` those where it is `secondary`;
  `volume_g` is the volume (as under `exercises/{id}`) of the `main` sets only.
- `exercises`: `{"range","exercises":[{"exercise_id","name","sessions":6,"last":{"day","weight_g","reps"}}]}` sorted by
  name; `last` is the top set of the latest session in the range, `null` when none. Hidden exercises appear only with
  sessions in the range.
- `exercises/{id}`: `{"exercise_id","name","range","sessions","bucket":"session"|"month","points":[{"day","weight_g","reps","volume_g","best","session_id"}]}`.
  `session_id` is the point's session in `bucket` `session`, `null` in `bucket` `month`.
  A session's top set is the heaviest, then most reps, then earliest; `volume_g` = Σ `weight_g` × `reps` × dumbbells (R45);
  `best` = heavier than every earlier session's top set (the first is not one). More than 100 sessions in the range →
  `bucket` `month`: one point per calendar month (`day` = its first day, top set of the month, summed volume, `best`
  if any session in it was). `bucket` `month` has at most 121 points. Unknown exercise → 404 `not_found`.

## MCP endpoint

`POST /mcp` serves the Model Context Protocol (modelcontextprotocol.io) to an AI assistant, statelessly, JSON
replies only, in both eras, decided per request:

- **Modern (2026-07-28)** when `params._meta["io.modelcontextprotocol/protocolVersion"]` is there. The request also
  carries `MCP-Protocol-Version` equal to it, `Mcp-Method` equal to `method` and, on `tools/call`, `Mcp-Name` equal
  to `params.name` (plain ASCII, or `=?base64?<standard base64 of UTF-8>?=`); missing, different or malformed is
  400 with JSON-RPC `-32020`. `_meta` needs `io.modelcontextprotocol/clientCapabilities` (an object): else 400,
  `-32602`. Another version is 400, `-32022`, `data: {"supported": ["2026-07-28", "2025-11-25", "2025-06-18"],
  "requested": <v>}`. Methods: `server/discover` (`supportedVersions`, `capabilities: {"tools": {}}`,
  `instructions`), `tools/list`, `tools/call`; another (`ping`, `initialize`, `resources/list` …) is 404, `-32601`.
  Every result has `"resultType": "complete"` and `_meta: {"io.modelcontextprotocol/serverInfo": {"name":
  "sibyl-workoutd", "version"}}`; `server/discover` and `tools/list` add `"ttlMs": 3600000, "cacheScope": "private"`.
- **Legacy (2025-11-25, 2025-06-18)** otherwise. `initialize` answers the client's `protocolVersion` when it is one
  of those two, else `2025-11-25`, with `capabilities: {"tools": {"listChanged": false}}`, `serverInfo` and
  `instructions`; no header needed. Every other request needs `MCP-Protocol-Version` `2025-11-25` or `2025-06-18`:
  missing or another is 400 `-32022` with the same `data` (on purpose, not "assume 2025-03-26": that revision is not
  served; MCP 2025-06-18 and 2025-11-25 say a server SHOULD assume it, so a client of that revision gets this
  refusal, which names the served versions, instead of a fallback). Methods: `ping` (`{}`), `tools/list`, `tools/call`; another is 200 with `-32601`. No `Mcp-Session-Id` is
  ever sent.
- **Both:** checks in this order: an `Origin` header → 403 (a JSON-RPC error without `id`; no browser has a reason
  to call `/mcp`); no live MCP token as `Authorization: Bearer` (scheme in any case) → 401 `unauthorized` in the
  API's error shape with `WWW-Authenticate: Bearer`; a body not sent as JSON → 415 `not_json`; over 64 KiB → 413
  `too_large`; not JSON → 400, `-32700`, `id` null; a batch (array), an `id` of null (or not a string or number), no
  `"jsonrpc": "2.0"`, no method, or `params` not an object → 400, `-32600`; then the era's rules. A notification
  (no `id`, such as `notifications/initialized`, whatever its header) gets 202 with no body. `GET` and `DELETE
  /mcp` are 405. `tools/call` of an unknown tool is 200 with `-32602`.
- Logged per call: `mcp: <method or tool> by token <id>: ok|<code>`; never the arguments, never the token. The
  token's `last_used_ms` moves at most once a minute.

### Tools

`tools/list` gives these, in this order, each with `title`, `description`, an `inputSchema` (`additionalProperties:
false`) and `annotations` (the reads `readOnlyHint: true`; the writes `readOnlyHint: false`, `destructiveHint: false`,
`idempotentHint` true only for `set_hidden` and `save_rotation`: `log_set`, `correct_set` and the creates of
`save_exercise` and `save_routine` repeat only with the same `request_id` within 15 minutes). Every record a tool returns has its `id` and `change_no`; a change to a stored record takes
`base_change_no` (0 for a new one). Weights in grams, days `YYYY-MM-DD`, times Unix ms.

| Tool | Arguments | Result (`structuredContent`) |
| --- | --- | --- |
| `list_exercises` | `include_hidden?` (false) | `{"exercises":[{id, change_no, hidden, name, short, primary, secondary, equipment, dumbbells, weight_g, sets, reps, rest_s, note, how}]}` by name |
| `list_routines` | `include_hidden?` | `{"routines":[{id, change_no, hidden, name, short, type, note, items:[{exercise_id, exercise_name, sets, reps, rest_s} \| {variant_block:true}], variants:[[…]]}], "rotation":{id, change_no, routine_ids}}` |
| `list_sessions` | `from_day?`, `to_day?`, `limit?` (1–100, 20) | `{"sessions":[{id, change_no, hidden, day, started_at_ms, routine_id, routine_name, variant, set_count, running}]}` newest first (dated sessions, hidden ones marked) |
| `get_session` | `session_id` | `{"session":{…}, "sets":[{id, change_no, hidden, exercise_id, exercise_name, set_no, weight_g, reps, logged_at_ms, corrects}]}` by `logged_at_ms` |
| `get_settings` | none | `{"settings":{change_no, weekly_target, remind_after_days, heads_up_days, session_gap_min, rest_alarm, rest_alarm_stop_s}}` (read only) |
| `get_stats` | `view` (`training_days`, `muscle_groups`, `exercises`, `exercise`), `range?` (12w), `today?`, `exercise_id?` | the matching `/api/v1/stats/*` reply |
| `log_set` | `request_id`, `exercise_id`, `weight_g` (0–500000), `reps` (0–100), `day?`, `routine_id?`, `variant?` | `{"session_id","set_id","set_no","started_session","repeated","change_no"}` |
| `correct_set` | `request_id`, `set_id`, `base_change_no`, `weight_g`, `reps` | `{"hidden_set_id","set_id","repeated","change_no"}` |
| `set_hidden` | `kind` (`exercise`, `routine`, `session`, `set`), `id`, `hidden`, `base_change_no` | `{"id","hidden","change_no"}` |
| `save_exercise` | `id` or `request_id`, `base_change_no`, any of `name, short, primary, secondary, equipment, dumbbells, weight_g, sets, reps, rest_s, note, how` | `{"id","repeated","change_no"}` |
| `save_routine` | `id` or `request_id`, `base_change_no`, any of `name, short, type, note, items, variants` | `{"id","repeated","change_no"}` |
| `save_rotation` | `routine_ids`, `base_change_no` | `{"id","change_no"}` |

The writes go through the records owner exactly as a web write does (the conflict rule, the content rules of "Web
writes", a logged set never changed in place): each is a few records in one edit, written by the server under its own
writer id, so the board pulls them as any web edit.

- **`log_set`** joins the running session (GLOSSARY "Running session") when its `routine_id` is the given one (none
  for none); then `variant` is ignored and a `day` other than the session's is `bad_day`. Else it starts a session in
  the same edit, which needs `day` within one day of the server's UTC date (`bad_day`; no logging for a past day).
  `set_no` is the exercise's shown sets in the session + 1; the set and a new session are logged at the server's now.
  The exercise must be stored, shown and readable (`bad_exercise`); `routine_id` a stored routine (`bad_routine`);
  `variant` (1-based) one of its variants (`bad_variant`).
- **`correct_set`** hides the stored, shown set (`already_hidden` when it is not) and writes a new one: the old
  set's data with `weight_g`, `reps` and `corrects` (the old id) replaced, every other key kept.
- **`save_exercise`, `save_routine`**: patch semantics (given fields replace, the rest stays, unknown keys too; an item
  keeps the keys of the stored item at its place when that names the same exercise; a new item starts from the
  exercise's own sets, reps and rest). A new exercise needs `name`, `primary`, `equipment` (`missing_field`) and
  takes `secondary` `[]`, `weight_g` 0, `sets` 3, `reps` 10, `rest_s` 90, `note` `""` and null `how`, `short`,
  `dumbbells`, `picture`, `picture_upload`, `handle_id`; a new routine needs `name` and takes type `full_body`. Items
  name stored exercises (`bad_exercise`); empty variants are dropped, and the block with the last one. `short`,
  `dumbbells` and `how` take `null` to clear. Exactly one of `id` and `request_id` (`bad_request_id`).
- **`save_rotation`** writes the seed rotation (`rotation` `main`) with stored routines only (`bad_routine`).
- **Request id** (GLOSSARY "Request id"): 1–64 characters of `[A-Za-z0-9_-]` (`bad_request_id`). A record a call
  creates gets the id `sha256("<tool>/<what>\n" + <the token's scope mcp:<id>> + "\n" + request_id)[..32]`
  (`log_set/set`, `log_set/session`, `correct_set/set`, `save_exercise/exercise`, `save_routine/routine`). When that id
  is stored, the call is a retry only if the stored record matches it (`log_set`: `exercise_id`, `weight_g`, `reps`,
  and against the session the set went into `routine_id`, a given `day`, and `variant` when the call started that
  session; `correct_set`: `corrects` and the numbers; `save_*`: every given field, names trimmed) and comes within 15
  minutes of the making (a set's `logged_at_ms`; else the stored version's `changed_at_ms`), and the record is not
  hidden: then it answers with the stored record and `repeated: true` and writes nothing. Else
  `request_id_used` ("this request_id already made <id> at <time>; send a new one").

**Errors.** An unknown tool is JSON-RPC `-32602`. Everything else is a tool result with `isError: true` and
`structuredContent` `{"error": <code>, "detail": <words>, "field"?: <data key>}` (the text item the same JSON), so the
assistant can correct itself: `bad_arguments` (the arguments do not fit the schema, unknown fields included; `detail`
says which), the codes above, `not_found`, `stale` ("the record changed since it was read: read it again"),
`bad_text` and `bad_value` with `field` (the content rules), `logged_record`, `kind_mismatch`, `unauthorized` (the
token was removed while the call waited: nothing is written), `bad_range`, `bad_today`, and `internal`.

## Rest alarm sounds

`GET /api/v1/sounds/{sound}/{seconds}.wav` (GLOSSARY "Rest alarm", "Rest alarm on Home Assistant"): no auth, so
Home Assistant's media player can fetch it; it holds nothing but the notes every copy of the web app carries.
`sound` is `chime`, `pulse`, `bell` or `triple_beep`; `seconds` 1–30 (digits only). The reply is a RIFF WAVE, PCM
16-bit mono at 44.1 kHz, with its `Content-Length`: the sound again and again, `ring_gap_s` after it ends, as the
web page rings it, up to the end of the last whole ring within `seconds` (no ring is cut; when not one fits, the
first ring whole, so Bell for 1 s is 2 s). Anything else is 404 `not_found`. `Cache-Control: public, max-age=3600`.
Nothing is drawn per request: the server draws each sound once at its start, ringing 30 s (about 2.6 MB each, 10.6 MB
in all), and every reply (HEAD the same) is that file's start under its own 44-byte header, sent from memory without
a copy.
The notes are `protocol/rest-alarm-sounds.json`, read by the web app (`server/web/src/app/pages/settings/sounds.ts`,
Web Audio) and the server (`server/src/slices/sounds/mod.rs`, band-limited like Web Audio's oscillators), so both sound alike.

The device's Speaker rest alarm calls `media_player.play_media` with `http://<its server address>/api/v1/sounds/
<the settings record's rest_alarm>/<Alarm stops after: 5, 10 or 30>.wav`, `media_content_type` `music`, `announce`
true, on every Alarm speaker at once (`entity_id` a list with several; else the media player). Each player itself fetches the file: it must reach the server at that address (plain HTTP, on the LAN).

## Fixtures

`fixtures/records/*.json` (valid records, at least one per kind, named `<kind>.json` or `<kind>-<variant>.json`), `push-request`, `push-response`, `changes-response`,
`pair-request`, `pair-response`, `error-invalid-record`, `ha-options` (an example only), and `conflicts.json`.
All use writer `d1d1…d1` (16 × `d1`); the pair token is an obvious fake.
