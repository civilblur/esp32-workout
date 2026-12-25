# Logging on the web (plan 5b) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The web app logs sessions like the board: a session page (wide and phone) with the carried weight, undo,
the rest timer, its alarm sound and a screen wake lock, the dumbbell and how-to layers; START, OTHER ROUTINE and the
session pill; a web outbox in IndexedDB so no set is lost without signal; set corrections on a session detail page;
exercise picture upload.

**Architecture:** The server gains server time on every reply, three `POST /records` rules (repeated writes, the
session's `variant` and `rest`, a set's `hidden`) and a pictures route over a new SQLite table. The web app ports the
board's session rules to `src/model/session.ts`, keeps the replica and a web outbox in IndexedDB behind one
`LocalStore` interface (an in-memory one in jsdom), shows pending writes over the replica, and counts against a
server clock offset. Pages are built from the mockups and the `Sb` design system.

**Tech Stack:** Rust 1.100.1 (axum 0.8, rusqlite 0.37, sha2; no new crate); React 19.3.1, TypeScript 6.0.3, Vite
8.4.6, Vitest 5.1.2 + jsdom, Playwright 1.66.1 (no new package); browser APIs IndexedDB, Web Audio, Screen Wake Lock,
`createImageBitmap` + canvas, `BroadcastChannel`.

**Spec:** `docs/superpowers/specs/2026-12-25-web-session-design.md` (every rule below is from it: its rulings WS1–WS22
and its "Copy" list). Also `docs/REQUIREMENTS.md` (P1, S1–S9, E15, Y3, Y11, Y12), `docs/GLOSSARY.md` (this plan's
terms are in already), `protocol/README.md`, `docs/features/session.md` (the board's rules), `docs/features/web-app.md`,
`server/web/docs/README.md`, `docs/DESIGN-LANGUAGE.md`, the plan 5 rulings W1–W44
(`docs/superpowers/plans/2026-12-25-web-app.md`), plan 6d (`docs/superpowers/plans/2026-12-25-home-assistant.md`,
"Plan 6d"; 5b takes over 6d-1, 6d-3 and the clock half of 6d-7). Mockups in `docs/mockups/project/`:
`WebSession.dc.html` (+ `WebSessionPhone`, `WebSessionRest`, `WebSessionRestPhone`, `WebSessionOverPhone`),
`WebDashboard.dc.html` (+ `WebDashboardPhone`), `WebSessionDetail.dc.html` (+ `WebSessionDetailPhone`),
`WebExercises.dc.html` (`screen` `uploaded`); the implementer reads each page's markup and `renderVals()` for layout,
words and `aria-label`s.

**Plan series:** 5 web app (done) → **5b (this)** → 6a–6c device Home Assistant → 6d real-time sync (the rest of it) →
6e web Home Assistant.

**Setup:** a worktree on a new branch from `main` (for example `/Users/caw/git/esp32-workout-5b-build`, branch
`plan-5b-web-session`); every path below is relative to it. Cargo commands run in `server/`, npm commands in
`server/web/`.

## Global Constraints

- Every Global Constraint of plan 5 stands, except its browser rule, which `server/web/CLAUDE.md` replaced: Playwright
  (headless or its own window) and Orca's browser through the `orca` CLI only; never the chrome-devtools MCP or
  claude-in-chrome, never `open <url>` into the owner's Chrome or Safari.
- `/Users/caw/git/esp32-music-display` and `/Users/caw/git/esp32-commute-simple` are read only. No serial port, no
  flash, no firmware product code; only Task 2 adds a firmware host test (`firmware/tests/host/`), run with
  `firmware/tools/test-host.sh`.
- **P1:** nothing deletes a record; a delete is `hidden: true`. A set is never changed in place: a correction hides
  the old set and writes a new one. A set or session write reaches the server only through the web outbox, and a
  pending write leaves it only when a reply confirms its `rev` (or it becomes a refused write). LOG OUT never erases
  `outbox` or `refused`.
- **Y12:** nothing here touches the board; it keeps working with the server down.
- Every word on a screen from `server/web/src/app/copy.ts` (lint-enforced, W30), the design system's own from
  `src/ds/locales/en.ts`; the words are the spec's "Copy" list and the mockups'. New terms: `docs/GLOSSARY.md` first
  (done for this plan's terms); `server/web/docs/vocabulary.md` before a new component or prop name.
- No new crate and no new npm package (WS12). Rust: `cargo test --locked`, `cargo clippy --locked --all-targets -- -D
  warnings`, `cargo fmt --check` after every server task. Web: `npm run check` and `npm run build` before each commit.
- Times: every time the session page writes or counts is `serverNow()` (Task 4); days are the browser's local dates
  of it (W11). Wire units `*_ms`, `*_g`.
- The board's numbers (WS3): weight 0–500 000 g in 250 g steps, reps 0–100, `+1 MIN` = 60 000 ms, the rest shown up to
  599 s over, LOG inert 1000 ms after a set.
- Look: tokens only, radius 0, no shadows but the mockups' layers', gradients only as DESIGN-LANGUAGE "Gradients";
  controls ≥ 44 px; WCAG AA; widths per `docs/mockups/RESPONSIVE.md` (wide ≥ 900, phone < 600).
- Tests: Vitest + jsdom for units and components (IndexedDB through `memoryStore`, Task 5); `npm run e2e` (Playwright,
  own servers on 18790/18791) for what needs a real browser; `npm run test:server` against its own `workoutd` on
  18789. Never the owner's server (port 8787, volume `server_workout-data`). Heavy runs (any `docker build`,
  `server/tools/smoke.sh`) through the shared test queue.
- Fast checks per task; the heavy checks only in Task 17.
- Commits: one per task, the message given in the task; each web task adds to `server/web/CHANGELOG.md`.

## Review Focus

1. **A set logged with no signal, then the tab closed.** Reopened later (offline over HTTPS, then online), the set is
   on the page at once and reaches the server once. Pinned by `outbox survives a new Outbox on the same store`
   (Task 6) and the e2e step `a set logged offline survives a reload and is sent once` (Task 16).
2. **The reply is lost after the server stored the batch.** The resend must be confirmed, not refused `stale`, and the
   set stored once. Pinned by `repeated_write_is_answered_with_the_stored_version` (Task 2) and `a resend after a lost
   reply leaves the outbox empty` (Task 6).
3. **The phone's clock is off by minutes.** Logged times and the countdown follow the server, so the board and the
   stats agree. Pinned by `serverNow follows the median offset` (Task 4) and `a set is logged at server time`
   (Task 7).
4. **A session started before midnight.** Sets after midnight join it and it counts for its start day. Pinned by
   `a set after midnight joins the session and keeps its day` (Task 7).
5. **A double tap, or two tabs.** One set per tap; two tabs sending the same entries store each once. Pinned by
   `a double tap on LOG SET logs one set` (Task 8) and `two outboxes sending one entry store it once` (Task 6).

---

## File map

| Path | Responsibility |
| --- | --- |
| `server/src/api/mod.rs` | server time on every reply (Task 1); the pictures routes (Task 3) |
| `server/src/store/records.rs` | repeated writes, logged-record rules, `bad_set` (Task 2) |
| `server/src/store/pictures.rs`, `server/src/api/pictures.rs`, `server/migrations/0002_pictures.sql` | pictures (Task 3) |
| `server/web/src/model/serverClock.ts` | the server clock offset (Task 4) |
| `server/web/src/model/localStore.ts` | IndexedDB and in-memory stores (Task 5) |
| `server/web/src/model/outbox.ts` | the web outbox (Task 6) |
| `server/web/src/model/session.ts` | the board's session rules, ported (Task 7) |
| `server/web/src/app/pages/session/` | the session page, its rest block, alarm, wake lock, layers (Tasks 8–10) |
| `server/web/src/app/pages/sessionDetail/` | the session detail page and set corrections (Task 13) |
| `server/web/src/app/pictures/` | the browser's JPEG maker (Task 14) |
| `server/web/e2e/session.spec.ts` | the session walk (Task 16) |

---

### Task 1: Server time on every reply (plan 6d's Task 6d-1, taken over)

**Files:**
- Modify: `server/src/api/mod.rs` (a `map_response` layer adding `X-Server-Time-Ms` from `AppState`'s `Clock`, written
  as the reply leaves), `protocol/README.md` ("Conventions": the header)
- Test: `server/tests/health.rs`

**Interfaces:**
- Produces: header `x-server-time-ms: <Unix ms>` on every reply (API, web page, assets, errors).

- [ ] **Step 1: Write** `server_time_header_on_every_reply`: with the fixed test clock at 1797872520000, `GET
  /api/v1/health`, a 404 (`GET /api/v1/nope`), a 401 (`GET /api/v1/me` without a cookie) and `GET /` each carry
  `x-server-time-ms: 1797872520000`.
- [ ] **Step 2: Run** `cargo test --locked server_time_header` → FAIL.
- [ ] **Step 3: Implement** the layer; the protocol README line: "Every reply carries `X-Server-Time-Ms`, the server's
  Unix time in ms as the reply leaves (GLOSSARY "Server time")."
- [ ] **Step 4: Run** `cargo test --locked server_time_header` → PASS; clippy; fmt.
- [ ] **Step 5: Commit** `feat(server): server time on every reply`.

### Task 2: Web writes for logging: repeated writes, the session's variant and rest, a set's hide (6d-3 widened)

**Files:**
- Modify: `server/src/store/records.rs` (`apply_web_writes`, `logged_record_kept`), `server/src/protocol.rs`
  (`bad_set` on a web write of a new `set`), `server/src/api/records.rs` (its detail), `protocol/README.md` ("Kinds and
  data fields": `session` gains `rest` `{"set_id","ends_at_ms"}`, `set` gains optional `corrects` (a set id); "Web
  writes": the three rules, `bad_set` in the codes table)
- Create: `protocol/fixtures/records/session-rest.json`, `protocol/fixtures/records/set-corrects.json`
- Test: `server/tests/web_records.rs`, `firmware/tests/host/session/session_record_test.cpp`

**Interfaces:**
- Produces (wire): a write equal to the stored version (same `kind`, `hidden`, `data`) → that stored version in the
  reply, no new version, `change_no` unchanged, whatever `base_change_no` (checked before `stale`); a stored `session`
  may change `hidden`, `variant`, `rest` (every other key equal); a stored `set` may change only `hidden` (its `data`
  equal); a new `set` whose `weight_g` is not an integer 0–500000 or `reps` not an integer 0–100 → 422
  `{"error":"invalid_record","detail":"bad_set","index":N}`.

- [ ] **Step 1: Write** in `web_records.rs`: `repeated_write_is_answered_with_the_stored_version` (a new set written with
  base 0, the same body again with base 0 → 200, the same `change_no`, `/changes` since the first reply's `change_no`
  empty); `repeated_write_of_a_hide` (hide a set, resend the hide with the old base → 200, no change);
  `web_write_may_move_rest_end` (stored session; the same data plus `rest` → stored);
  `web_write_may_change_session_variant`; `web_write_may_not_change_session_day` (`day` changed → 422
  `logged_record`); `web_write_may_hide_a_set` (stored set, same data, `hidden: true` → stored);
  `web_write_may_not_change_a_set` (`weight_g` changed on a stored set → 422 `logged_record`); `bad_set_is_refused`
  (a new set with `weight_g` −250, `"8000"` or 500250, or `reps` 101 → 422 `bad_set` with its index; nothing stored).
  Keep the existing tests.
- [ ] **Step 2: Write** in `session_record_test.cpp`: `session_record.keeps_rest` and `session_record.set_keeps_corrects`
  (decode the new fixtures, encode: `rest` / `corrects` come back equal, the board's `other_keys`).
- [ ] **Step 3: Run** `cargo test --locked --test web_records` → FAIL (the new ones); `firmware/tools/test-host.sh
  -tc='session_record*'` → PASS already (the board keeps unknown keys; the test pins it).
- [ ] **Step 4: Implement** (`logged_record_kept` compares the two `data` objects with the changeable keys removed from
  both; the repeated-write check compares the stored `kind`, `hidden`, `data` before the base check).
- [ ] **Step 5: Run** `cargo test --locked` → PASS; clippy; fmt.
- [ ] **Step 6: Commit** `feat(server): web writes for logging on the web`.

### Task 3: Pictures on the server

**Files:**
- Create: `server/migrations/0002_pictures.sql` (`CREATE TABLE pictures (id TEXT PRIMARY KEY, bytes BLOB NOT NULL,
  created_at_ms INTEGER NOT NULL)`), `server/src/store/pictures.rs`, `server/src/api/pictures.rs`
- Modify: `server/src/store/mod.rs` (`MIGRATIONS` gains `(2, …)`), `server/src/api/mod.rs` (routes),
  `protocol/README.md` (exercise `picture_upload`; endpoint rows; errors `not_jpeg`, `bad_picture`, `pictures_full`)
- Test: `server/tests/pictures.rs`, `server/tests/backup.rs`

**Interfaces:**
- Produces: `POST /api/v1/pictures` (web auth, `Content-Type: image/jpeg`, body ≤ 262144 bytes) → 201 new / 200 known
  `{"picture_id":"<32 hex>"}` (the first 32 hex of the SHA-256 of the bytes); 415 `not_jpeg` (any other type, checked
  before the body); 413 `too_large`; 422 `bad_picture` (not starting `FF D8 FF` or not ending `FF D9`); 507
  `pictures_full` (stored bytes + these > 67108864). `GET /api/v1/pictures/{id}` (either auth) → 200 `image/jpeg`,
  `Cache-Control: private, max-age=31536000, immutable`, `X-Content-Type-Options: nosniff`; 404 `not_found` (also for an
  id that is not 32 lowercase hex). `store::pictures::{put(c, bytes, now_ms) -> Result<(String, bool), StoreError>,
  get(c, id) -> Result<Option<Vec<u8>>, StoreError>, total_bytes(c) -> Result<i64, StoreError>}`.

- [ ] **Step 1: Write** `pictures.rs`: `upload_and_read_back` (bytes `FF D8 FF E0 … FF D9` → 201, id = the sha256
  prefix; GET returns the same bytes and the headers); `same_bytes_same_id` (a second POST → 200, one row);
  `needs_jpeg_type` (`image/png`, `text/plain` → 415); `needs_web_auth` (no cookie → 401; a device token → 401);
  `bad_bytes` (`89 50 4E 47 …` → 422 `bad_picture`); `too_large` (262145 bytes → 413); `full` (64 MiB of rows put
  through the store, then POST → 507); `unknown_or_malformed_id_is_404`. In `backup.rs`: `backup_carries_pictures` (a
  picture stored, a backup made, the copy opened: the row is there).
- [ ] **Step 2: Run** `cargo test --locked --test pictures --test backup` → FAIL.
- [ ] **Step 3: Implement** (axum `Bytes` under `DefaultBodyLimit::max(262144)` on the route; the type check before the
  body is read, as `JsonBody` does; `sha2` is in the crate list).
- [ ] **Step 4: Run** `cargo test --locked` → PASS; clippy; fmt.
- [ ] **Step 5: Commit** `feat(server): exercise pictures`.

### Task 4: The web's server clock (6d-7's clock half, taken over)

**Files:**
- Create: `server/web/src/model/serverClock.ts`
- Modify: `server/web/src/api/client.ts` (every reply's `X-Server-Time-Ms` → `noteServerTime`; `uploadPicture`),
  `server/web/src/api/types.ts`
- Test: `server/web/src/model/serverClock.test.ts`, `server/web/src/api/client.test.ts`

**Interfaces:**
- Produces: `export function noteServerTime(serverMs: number, sentAt: number, receivedAt: number): void` (offset =
  `serverMs + (receivedAt − sentAt) / 2 − receivedAt`, the last 5 kept); `export function serverNow(): number`
  (`Date.now()` + the median offset; `Date.now()` before any sample); `export function serverOffset(): number | null`;
  `export function restoreServerOffset(ms: number): void` (Task 5 keeps it in the cache);
  `ApiClient.uploadPicture(jpeg: Blob): Promise<{ picture_id: string }>` (POST with `content-type: image/jpeg`);
  `export function pictureUrl(id: string): string` (`/api/v1/pictures/<id>`, in `client.ts`).

- [ ] **Step 1: Write**: `serverNow follows the median offset` (samples with offsets 100, 120, 5000, 110, 115 →
  `serverNow() === Date.now() + 115` under fake timers); `no sample: the browser's clock`; `a restored offset counts
  until samples come`; in `client.test.ts`: `every reply notes the server time` (a fake fetch with the header →
  `serverOffset()` set; without it → unchanged); `uploadPicture sends image/jpeg`.
- [ ] **Step 2: Run** `npx vitest run src/model/serverClock.test.ts src/api/client.test.ts` → FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `feat(web): the server clock`.

### Task 5: The local store and the replica cache

**Files:**
- Create: `server/web/src/model/localStore.ts`, `server/web/src/model/localStoreSuite.ts` (the shared test suite)
- Modify: `server/web/src/model/replica.ts` (start from the cache, write pulled pages to it, `clear()` erases `records`
  and `meta`), `server/web/src/app/AuthGate.tsx` (server unreachable at start with a cached `username` → enter the app
  offline), `server/web/src/main.tsx` (open the store once, before the app)
- Test: `server/web/src/model/localStore.test.ts`, `server/web/src/model/replica.test.ts`,
  `server/web/src/app/AuthGate.test.tsx`

**Interfaces:**
- Produces:
  ```ts
  export interface ReplicaMeta { cursor: number; dbId: string; serverOffsetMs: number | null; username: string }
  export interface PendingWrite { id: string; kind: 'set' | 'session'; patch: Record<string, unknown>; hidden?: boolean; rev: number; queuedAtMs: number }
  export interface RefusedWrite extends PendingWrite { error: string; detail: string; refusedAtMs: number }
  export interface LocalStore {
    readonly durable: boolean;                       // false for the in-memory store (no IndexedDB)
    loadReplica(): Promise<{ records: PulledRecord[]; meta: ReplicaMeta | null }>;
    savePage(records: PulledRecord[], meta: ReplicaMeta): Promise<void>;   // one transaction
    clearReplica(): Promise<void>;                   // records + meta only
    outbox(): Promise<PendingWrite[]>;               // in queue order
    putPending(write: PendingWrite): Promise<void>;
    removePending(id: string, rev: number): Promise<boolean>;  // only when rev matches
    refuse(write: RefusedWrite): Promise<void>;      // out of outbox, into refused, one transaction
    refused(): Promise<RefusedWrite[]>;
  }
  export function openIdbStore(name?: string): Promise<LocalStore>;  // 'sibyl-workout' v1: stores records, meta, outbox, refused; durability 'strict'
  export function memoryStore(): LocalStore;
  export function openLocalStore(): Promise<LocalStore>;             // IndexedDB, else memoryStore()
  export function runLocalStoreSuite(make: () => Promise<LocalStore>, t: { test: TestFn; expect: ExpectFn }): void;  // localStoreSuite.ts
  ```
  `Replica` gains a constructor option `store: LocalStore`; `loaded()` is true once the cache gave records.

- [ ] **Step 1: Write** `localStore.test.ts`: `runLocalStoreSuite(async () => memoryStore(), …)` with `removePending only
  with the same rev`, `refuse moves a write`, `clearReplica keeps the outbox and refused`, `outbox keeps queue order`
  (Task 16 runs the same suite in Chromium on `openIdbStore`). `replica.test.ts`: `starts from the cache, then pulls from
  its cursor`; `a pulled page is cached with its cursor`; `a new db_id empties the cache`; `clear erases the cache, not
  the outbox`. `AuthGate.test.tsx`: `server unreachable with a cached replica opens the app offline`; `without a cache
  it shows the unreached screen as now`.
- [ ] **Step 2: Run** `npx vitest run src/model/localStore.test.ts src/model/replica.test.ts src/app/AuthGate.test.tsx` →
  FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `feat(web): the replica cache in IndexedDB`.

### Task 6: The web outbox

**Files:**
- Create: `server/web/src/model/outbox.ts`
- Modify: `server/web/src/model/replica.ts` (`snapshot()` lays pending writes over held records; `heldRecord(id)`),
  `server/web/src/model/ReplicaProvider.tsx` (make the `Outbox`; flush on `online`, visibility, login and after each
  refresh; `useOutbox()`, `useOutboxState()`)
- Test: `server/web/src/model/outbox.test.ts`, `server/web/src/model/replica.test.ts`

**Interfaces:**
- Consumes: `LocalStore`, `PendingWrite`, `RefusedWrite` (Task 5); `ApiClient.writeRecords`; `serverNow` (Task 4).
- Produces:
  ```ts
  export interface OutboxState { waiting: number; refused: number; durable: boolean; sending: boolean }
  export interface BroadcastChannelLike { postMessage(m: unknown): void; addEventListener(t: 'message', f: () => void): void; close(): void }
  export class Outbox {
    constructor(opts: { store: LocalStore; api: ApiClient; replica: Replica; channel?: BroadcastChannelLike; now?: () => number });
    enqueue(writes: Array<Omit<PendingWrite, 'rev' | 'queuedAtMs'>>): Promise<void>;  // one transaction; merges per id (patch over patch, rev + 1); resolves when stored
    pending(): PendingWrite[];
    flush(): Promise<void>;          // one at a time; a call during a flush runs one more after it
    state(): OutboxState;
    subscribe(listener: () => void): () => void;
  }
  export function toWebWrite(p: PendingWrite, held: PulledRecord | undefined): WebWrite;
    // base = held?.change_no ?? 0; data = { ...held?.data, ...p.patch }; hidden = p.hidden ?? held?.hidden ?? false
  ```
  Send rules (WS9): batches of ≤ 100 in queue order; 200 → `removePending(id, sentRev)` and the reply into the replica;
  no answer or 5xx → backoff 2000, 4000, 8000, 16000, then 30000 ms; 401 → wait until `flush()` is called again; 409 →
  `replica.refresh()` and once more at once; 422 at `index` i → send `[0, i)` alone, `refuse(entry i)`, go on; 413 →
  halve. `navigator.storage.persist()` on the first enqueue where it exists. The channel (`new
  BroadcastChannel('sibyl-outbox')`) posts after every store change; a message re-reads the store.

- [ ] **Step 1: Write** `outbox.test.ts` (memory store, fake API, fake timers): `enqueue resolves after the store has it`;
  `pending writes show in the snapshot`; `toWebWrite patches over the held record` (a hide-only patch → the stored data
  untouched); `merge keeps one entry per id`; `a newer rev survives the reply to the older`; `a resend after a lost reply
  leaves the outbox empty` (the fake API stores the first batch and then throws `offline`; the next flush gets the
  stored version back as a repeated write → an empty outbox, one record); `offline backs off 2, 4, 8, 16, 30 s`; `409
  refreshes and sends again once`; `422 at index 1 refuses that one and sends the rest`; `outbox survives a new Outbox on
  the same store`; `two outboxes sending one entry store it once` (two `Outbox` over one memory store and a fake server
  with the repeated-write rule); `401 waits for the next flush`.
- [ ] **Step 2: Run** `npx vitest run src/model/outbox.test.ts src/model/replica.test.ts` → FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `feat(web): the web outbox`.

### Task 7: The board's session rules, ported

**Files:**
- Create: `server/web/src/model/session.ts`
- Modify: `server/web/src/model/records.ts` (`Session.rest`, `LoggedSet.corrects`)
- Test: `server/web/src/model/session.test.ts`, `server/web/src/model/records.test.ts`

**Interfaces:**
- Consumes: `Snapshot`, `Session`, `LoggedSet`, `Exercise`, `Routine` (records.ts), `isSetCounted`, `isSessionCounted`
  (counted.ts), `sessionItems`, `nextVariant`, `variantName` (suggestion.ts), `runningSession` (summary.ts), `localDay`
  (days.ts), `newId` (ids.ts).
- Produces (each a port of `firmware/components/session/src/model/session_rules.cpp`, `rest_timer.cpp` or
  `app/src/ui/session_controller.cpp`, named after it):
  ```ts
  export const WEIGHT_STEP_G = 250, MAX_WEIGHT_G = 500_000, MAX_REPS = 100, REST_STEP_MS = 60_000, MAX_OVER_S = 599, LOG_HOLD_MS = 1000;
  export interface SessionRow { exercise: Exercise; sets: number; reps: number; restS: number; tag: string | null; done: number }
  export function sessionRows(s: Snapshot, routine: Routine | null, variantIndex: number, sessionId: string | null): SessionRow[];
    // the routine's items on that variant; then this session's exercises not among them (another variant's, with their tag);
    // no routine or nothing to show: the session's logged exercises in first-logged order at their own sets, reps and rest
  export function findSelected(rows: SessionRow[], tappedId: string | null): number;
  export function prefill(s: Snapshot, row: SessionRow, sessionId: string | null, setNumber: number): { weightG: number; reps: number };
  export function countSetsDone(s: Snapshot, sessionId: string, exerciseId: string): number;
  export function loggedExerciseIds(s: Snapshot, sessionId: string): string[];
  export interface LogSetRequest { routineId: string | null; variantIndex: number; exerciseId: string; weightG: number; reps: number }
  export interface NewRecord { id: string; kind: 'set' | 'session'; patch: Record<string, unknown> }
  export function planLogSet(s: Snapshot, request: LogSetRequest, nowMs: number, makeId?: () => string): { session: NewRecord | null; set: NewRecord };
  export function lastSetOf(s: Snapshot, sessionId: string, exerciseId: string): LoggedSet | null;  // what UNDO hides
  export function restOf(s: Snapshot, routine: Routine | null, rows: SessionRow[], exerciseId: string): number;  // get_rest_s
  export function restEndMs(session: Session, last: LoggedSet, restS: number): number;  // rest.endsAtMs when rest.setId is last.id, else last.loggedAtMs + restS × 1000
  export interface RestView { shown: boolean; over: boolean; seconds: number; permille: number }
  export function restView(endMs: number, totalMs: number, nowMs: number): RestView;
  export function correction(old: LoggedSet, weightG: number, reps: number, makeId?: () => string): Array<{ id: string; kind: 'set'; patch: Record<string, unknown>; hidden?: boolean }>;
    // [the old set: patch {}, hidden true; a new set: the old data with weight_g, reps and corrects = old.id]
  ```
  `Session` gains `rest: { setId: string; endsAtMs: number } | null`; `LoggedSet` gains `corrects: string | null`; both
  keep their raw `data` as now (W9).

- [ ] **Step 1: Write** `session.test.ts`, porting the cases and values of
  `firmware/tests/host/session/session_rules_test.cpp` (`get_prefill`, `plan_log_set`, `count_sets_done`,
  `get_logged_exercise_ids`, counted sessions and sets) and `rest_timer_test.cpp` (`get_rest`: before the end, at it,
  599 s over shown, 600 s over gone, a clock set back), plus: `a set is logged at server time` (`planLogSet` with `nowMs`
  1797872520000 → `logged_at_ms` and `started_at_ms` 1797872520000, `day` its Stockholm date); `a set after midnight
  joins the session and keeps its day` (started 23:50, a set at 00:20 within the gap → the same session, `day`
  unchanged); `another routine starts a new session`; `the rest end follows rest.ends_at_ms only for the last set`;
  `another variant's logged exercise stays in the rows with its tag`; `correction hides the old set and adds one that
  corrects it`. In `records.test.ts`: `rest and corrects round-trip, unknown keys stay`.
- [ ] **Step 2: Run** `npx vitest run src/model/session.test.ts src/model/records.test.ts` → FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `feat(web): the session rules`.

### Task 8: The session page: list, form, logging, undo, variant

**Files:**
- Create: `server/web/src/app/pages/session/SessionPage.tsx`, `SessionList.tsx`, `SessionForm.tsx`, `useSessionModel.ts`,
  `server/web/src/ds/components/SbSplitButton/` (component, css, examples, README, test; layer elements; in
  `docs/vocabulary.md` and the barrel)
- Modify: `server/web/src/app/router.ts` (routes `{ name: 'session'; routineId: string | null; variant: number | null }`
  for `/session?routine=&variant=` and `{ name: 'session_detail'; id: string }` for `/sessions/:id`),
  `server/web/src/app/AppFrame.tsx` (the pages), `server/web/src/app/copy.ts` (`session.*`),
  `server/web/src/model/ReplicaProvider.tsx` (a refresh every 15 000 ms while a session page is shown and visible, WS16)
- Test: `server/web/src/app/pages/session/SessionPage.test.tsx`, `server/web/src/app/router.test.ts`,
  `SbSplitButton.test.tsx`

**Interfaces:**
- Consumes: Task 7's functions; `Outbox.enqueue` (Task 6); `serverNow` (Task 4); `SbStepper`, `SbSegmented`, `SbPage`,
  `MuscleIcon`.
- Produces: `SbSplitButton` props `{ label: string; onClick(): void; menuLabel: string; menu: ReactNode; disabled?:
  boolean; menuDisabled?: boolean }` (the menu opens above it and closes on an outside tap, Escape or a second tap:
  DESIGN-LANGUAGE "Menus"); `useSessionModel(route): SessionModel` with `{ routine, session, variantIndex, rows,
  selected, form, canLog, logSet(), undo(), setVariant(i), select(i), setWeight(g), setReps(n) }`.

- [ ] **Step 1: Write** `SessionPage.test.tsx` (memory store, fake API, the seed snapshot, fake timers): `opens the
  suggested routine not started` (NOT STARTED, the first exercise with sets left selected, no pill, LOG SET 1, the menu
  part disabled); `LOG SET writes a session and a set through the outbox` (two pending writes, then IN PROGRESS and SET 2
  OF 3); `a double tap on LOG SET logs one set` (two clicks 300 ms apart → one set; at 1000 ms LOG works again); `the
  form starts at the carried weight` (a past session at 14 kg → 14); `UNDO SET 2 hides the exercise's last set`; `the
  variant before the first set picks the session's variant`; `the variant of a running session writes it`; `a logged
  exercise of the other variant stays last with its tag` (the mockup's `variant` state); `a routine gone lists the logged
  exercises`; `/session with no running session goes to the dashboard`; `past the plan the label reads SET 4`; the phone
  (390 px) and wide (1280 px) layouts: one segmented variant switch in the header on both, the phone header's ‹ HOME
  read out "Home" before the first set. `router.test.ts`: the two routes round-trip through `hrefOf`.
- [ ] **Step 2: Run** `npx vitest run src/app/pages/session src/app/router.test.ts src/ds/components/SbSplitButton` →
  FAIL; implement from `WebSession.dc.html` (`log`, `menu`, `start`, `variant`); → PASS.
- [ ] **Step 3: Commit** `feat(web): the session page`.

### Task 9: The rest timer, its alarm and the screen wake lock

**Files:**
- Create: `server/web/src/app/pages/session/RestBlock.tsx`, `useRestAlarm.ts`, `useWakeLock.ts`, `useAudioUnlock.ts`
- Modify: `server/web/src/app/pages/settings/sounds.ts` (`scheduleRestAlarm`), `SessionForm.tsx`, `copy.ts`
- Test: `server/web/src/app/pages/session/RestBlock.test.tsx`, `useRestAlarm.test.ts`, `useWakeLock.test.ts`,
  `server/web/src/app/pages/settings/sounds.test.ts`

**Interfaces:**
- Consumes: `restEndMs`, `restView`, `restOf`, `REST_STEP_MS`, `MAX_OVER_S` (Task 7); `Outbox.enqueue`; `serverNow`;
  `AudioLike`, `getAudioContext` (sounds.ts).
- Produces: `export function scheduleRestAlarm(kind: RestAlarm, ctx: AudioLike, inS: number): () => void` (the recipe's
  tones from `ctx.currentTime + inS`; the returned function stops them); `useRestAlarm(endMs: number | null, kind:
  RestAlarm): { needsTap: boolean }` (schedules while the end is ahead, again when it moves, cancels on unmount, never
  plays more than 2 s late; `needsTap` while no context runs); `useAudioUnlock(): void` (the first `pointerdown` or
  `keydown` on the page calls `getAudioContext()`); `useWakeLock(active: boolean): 'held' | 'unavailable' | 'refused'`
  (`navigator.wakeLock.request('screen')` while active and visible, again on `visibilitychange` → visible, released when
  inactive or unmounted; `unavailable` when the API is missing or `!isSecureContext`).

- [ ] **Step 1: Write**: `RestBlock.test.tsx`: `counts down from the last set` (rest 90 s, 38 s gone → `0:52`, the line at
  42 %); `+1 MIN writes rest.ends_at_ms` (a pending session write with `rest` `{set_id, ends_at_ms: end + 60000}`);
  `counts up in the accent at the end and +1 MIN goes` (`+0:08`); `gone past 9:59 over`; `the next set ends the rest`;
  `a pulled rest end moves the countdown`. `useRestAlarm.test.ts` (a fake `AudioLike`): `scheduled at the rest's end`
  (`start` at `currentTime + 52`); `moved by +1 MIN` (the first stopped, a second at `+112`); `Off schedules nothing`;
  `not played late` (the end 3 s ago → nothing); `needsTap until a tap` (and "Tap anywhere to hear the rest alarm." shows
  under the countdown). `useWakeLock.test.ts` (a fake `navigator.wakeLock`): `held while visible`, `asked again when
  visible`, `released on leave`, `unavailable over plain HTTP` (and the form's foot shows "The screen may sleep. Open
  the app at its https:// address to keep it on."). `sounds.test.ts`: `scheduleRestAlarm starts each tone after inS`.
- [ ] **Step 2: Run** `npx vitest run src/app/pages/session src/app/pages/settings/sounds.test.ts` → FAIL; implement from
  `WebSession.dc.html` (`rest`, `over`, `waiting`, `start`); → PASS.
- [ ] **Step 3: Commit** `feat(web): the rest timer, its alarm and the wake lock`.

### Task 10: The how-to and dumbbell layers on the session page

**Files:**
- Create: `server/web/src/app/pages/session/HowToLayer.tsx`, `DumbbellLayer.tsx`
- Modify: `SessionForm.tsx`, `copy.ts`
- Test: `server/web/src/app/pages/session/layers.test.tsx`

**Interfaces:**
- Consumes: `SbLayer` (look layer), `planDumbbell` (`src/model/dumbbell.ts`), `DumbbellDrawing`, `ExercisePicture`
  (`src/app/graphics/`; its `uploadId` comes in Task 14).
- Produces: `HowToLayer({ exercise, open, onClose })`, `DumbbellLayer({ exercise, weightG, open, onClose, onUse(weightG) })`;
  the WEIGHT label is the dumbbell layer's button only for a dumbbell exercise.

- [ ] **Step 1: Write** `layers.test.tsx`: `how-to shows NOTE beside the picture and STEPS below, a step a line`
  (shoulder press's five seeded steps, their numbers hanging); `without a note STEPS stands beside the picture`;
  `without steps: "No steps yet." and EDIT STEPS links to the exercise`; `the dumbbell layer shows the load and USE takes
  the other one` (8 kg → LOADED 8.25; USE 7.25 KG sets the form to 7.25 kg); `a barbell exercise's WEIGHT opens nothing`;
  `× is the only exit` (Escape closes too, as `SbLayer` does).
- [ ] **Step 2: Run** `npx vitest run src/app/pages/session/layers.test.tsx` → FAIL; implement from `WebSession.dc.html`
  (`howto`, `dumbbell`); → PASS.
- [ ] **Step 3: Commit** `feat(web): how-to and dumbbell layers on the session page`.

### Task 11: START, OTHER ROUTINE and the session pill

**Files:**
- Modify: `server/web/src/app/pages/DashboardPage.tsx` (the split bar), `server/web/src/ds/components/SbAppShell/` (prop
  `pill`), `server/web/src/ds/components/SbPage/` (the shell's pill at the top bar's end below 900 px; prop `hidePill`),
  `server/web/src/app/AppFrame.tsx` (the pill from `runningSession`), `copy.ts`, `server/web/docs/vocabulary.md`
- Create: `server/web/src/app/pages/OtherRoutineLayer.tsx`
- Test: `server/web/src/app/pages/DashboardPage.test.tsx`, `server/web/src/app/AppFrame.test.tsx`, `SbAppShell.test.tsx`

**Interfaces:**
- Consumes: `suggestNext`, `isStartable`, `nextVariant`, `variantName` (suggestion.ts), `runningSession` (summary.ts),
  `hrefOf({ name: 'session', … })` (Task 8).
- Produces: `SbAppShellProps.pill?: { label: string; href: string; ariaLabel: string; current?: boolean }` (wide: the
  side menu's first item over a divider; below 900 px: the top bar's end of every `SbPage` without `hidePill`);
  `SbPageProps.hidePill?: boolean` (the session page's phone header).

- [ ] **Step 1: Write**: `the bar's main part opens the suggested routine's session page` (`/session?routine=<B>&variant=1`,
  no forward chevron); `the chevron part opens OTHER ROUTINE with the other startable routines and their next variant`
  (Routine A · A2, never Routine B; a row opens its session page); `no chevron part without another startable routine`;
  `IN PROGRESS opens /session and has no chevron part`; `a running session whose routine is gone and has no exercise
  left takes no tap`. `AppFrame.test.tsx`: `the pill shows on every page while a session runs` (wide: the first menu
  item; phone: the top bar's end), `not in the phone session page's header`, `it goes when the gap passes`.
- [ ] **Step 2: Run** `npx vitest run src/app/pages/DashboardPage.test.tsx src/app/AppFrame.test.tsx
  src/ds/components/SbAppShell src/ds/components/SbPage` → FAIL; implement from `WebDashboard.dc.html` (`rested`,
  `running`, `other`); → PASS.
- [ ] **Step 3: Commit** `feat(web): start, other routine and the session pill`.

### Task 12: The outbox on screen and at LOG OUT

**Files:**
- Modify: `server/web/src/app/ServerBanner.tsx` (the waiting count, refused writes), `server/web/src/app/AuthGate.tsx` and
  `AppFrame.tsx` (LOG OUT asks while writes wait; it erases only the replica cache), `SessionPage.tsx` (the no-IndexedDB
  line), `server/web/src/app/pages/stats/SessionLog.tsx` (HIDE / UNHIDE through the outbox, WS5), `copy.ts`
- Test: `server/web/src/app/ServerBanner.test.tsx` (new), `server/web/src/app/AuthGate.test.tsx`,
  `server/web/src/app/pages/stats/statsSections.test.tsx`

**Interfaces:**
- Consumes: `useOutboxState()`, `useOutbox()` (Task 6), `SbConfirm`.

- [ ] **Step 1: Write**: `offline with 3 waiting: "Can't reach the server. 3 waiting on this browser."`; `offline with
  none waiting: "Can't reach the server." as now`; `a refused write: "1 refused by the server, kept on this browser."`
  (online too); `LOG OUT with 3 waiting asks first` ("Log out with 3 waiting?", "They stay on this browser and are sent
  when you log in again.", CANCEL keeps the session, LOG OUT logs out); `LOG OUT keeps the outbox and erases the replica
  cache`; `the next login sends the outbox`; `without IndexedDB the session page says "This browser can't keep sets while
  offline."`; `Stats HIDE goes through the outbox`.
- [ ] **Step 2: Run** `npx vitest run src/app/ServerBanner.test.tsx src/app/AuthGate.test.tsx src/app/pages/stats` → FAIL;
  implement (the banner from `WebSession.dc.html` `waiting`); → PASS.
- [ ] **Step 3: Commit** `feat(web): the outbox on screen`.

### Task 13: The session detail page and set corrections

**Files:**
- Create: `server/web/src/app/pages/sessionDetail/SessionDetailPage.tsx`, `SetEditor.tsx`, `sessionDetailModel.ts`
- Modify: `server/web/src/app/pages/stats/SessionLog.tsx` (the date links to `/sessions/<id>`), `AppFrame.tsx`, `copy.ts`
- Test: `server/web/src/app/pages/sessionDetail/SessionDetailPage.test.tsx`, `sessionDetailModel.test.ts`

**Interfaces:**
- Consumes: `correction` (Task 7); `Outbox.enqueue`; `useLeaveGuard` (W34); `SbStepper`.
- Produces: `sessionDetail(s: Snapshot, sessionId: string): { session: Session; groups: Array<{ exercise: Exercise |
  null; tag: string | null; sets: LoggedSet[] }> } | null` (first-logged order; a hidden set left out while a visible set
  `corrects` it).

- [ ] **Step 1: Write**: `sessionDetailModel.test.ts`: `groups by exercise in first-logged order`; `a corrected set shows
  the new values once`; `hiding the correcting set shows the old one, hidden`. `SessionDetailPage.test.tsx`: `HIDE hides a
  set at once and UNHIDE shows it`; `SAVE writes a correction` (two pending writes: the old set hidden with its data
  untouched, a new set with `corrects`); `"Unsaved changes" until SAVE, and leaving asks`; `HIDE SESSION hides the
  session`; `a hidden set opens no editor`; phone: a visible row ends in the forward chevron and its editor is a
  sub-view whose back reads the date; wide: the selected row is marked; `the Stats log's date opens the page`; an
  unknown id shows the not-found page.
- [ ] **Step 2: Run** `npx vitest run src/app/pages/sessionDetail src/app/pages/stats` → FAIL; implement from
  `WebSessionDetail.dc.html` (`list`, `edit`, wide and phone); → PASS.
- [ ] **Step 3: Commit** `feat(web): session detail and set corrections`.

### Task 14: Picture upload

**Files:**
- Create: `server/web/src/app/pictures/makeJpeg.ts`
- Modify: `server/web/src/model/records.ts` (`Exercise.pictureUpload: string | null`, read and written as
  `picture_upload`), `server/web/src/app/pages/exercises/exerciseDraft.ts` + `exerciseFields.tsx` (CHOOSE PICTURE, USE
  BUILT-IN or REMOVE PICTURE, the status, help and board lines), `server/web/src/app/graphics/ExercisePicture.tsx`
  (`uploadId`: an `<img>` of `pictureUrl(id)`; the built-in picture or the muscle icon on an error), every caller of
  `ExercisePicture` for an exercise, `copy.ts`
- Test: `server/web/src/app/pictures/makeJpeg.test.ts`, `server/web/src/app/pages/exercises/ExercisesPage.test.tsx`,
  `server/web/src/app/graphics/ExercisePicture.test.tsx`, `server/web/src/model/records.test.ts`

**Interfaces:**
- Consumes: `ApiClient.uploadPicture`, `pictureUrl` (Task 4).
- Produces: `export interface ImageCodec { decode(file: Blob): Promise<{ width: number; height: number; draw(ctx:
  CanvasRenderingContext2D, sx: number, sy: number, side: number, size: number): void }>; encode(canvas:
  HTMLCanvasElement, quality: number): Promise<Blob> }` (the browser's: `createImageBitmap`, a canvas, `toBlob('image/jpeg',
  q)`); `export async function makeJpeg(file: Blob, codec?: ImageCodec): Promise<Blob>` (refuses a file over 20 971 520
  bytes, an undecodable one and a square side under 120; the centred square scaled to min(side, 480); quality 0.85, 0.7,
  0.5 until ≤ 262 144 bytes, else refused); `class MakeJpegError extends Error { code: 'too_large' | 'unreadable' |
  'too_small' }`.

- [ ] **Step 1: Write** (a fake `ImageCodec`): `makeJpeg crops the centred square and scales to 480` (3000 × 2000 → drawn
  from x 500, side 2000, size 480); `a small square keeps its size` (300 × 400 → 300); `under 120 px is refused`;
  `lowers the quality until it fits` (0.85 → 300 KiB, 0.7 → 200 KiB → the 0.7 blob); `over 20 MB is refused`.
  `ExercisesPage`: `CHOOSE PICTURE uploads and shows it as the draft's` (status "New picture, not saved yet"; SAVE writes
  `picture_upload`, then "Uploaded picture"); `USE BUILT-IN goes back to the built-in picture`; `an exercise without one
  says REMOVE PICTURE`; the error lines "Can't read this picture.", "Too small: at least 120 px.", "Too large: 20 MB at
  most.", "Not uploaded. Try again.". `ExercisePicture`: `an upload shows the img and falls back on an error`.
  `records`: `picture_upload round-trips and unknown keys stay`.
- [ ] **Step 2: Run** `npx vitest run src/app/pictures src/app/pages/exercises src/app/graphics src/model/records.test.ts`
  → FAIL; implement from `WebExercises.dc.html` (`uploaded`); → PASS.
- [ ] **Step 3: Commit** `feat(web): exercise picture upload`.

### Task 15: REORDER's DONE as a plain button

**Files:**
- Modify: `server/web/src/app/pages/routines/RoutinePhoneEditor.tsx` (the REORDER / DONE button stays `secondary` while
  on; SAVE is the only primary), `docs/features/web-app.md` ("Reordering a routine")
- Test: `server/web/src/app/pages/routines/RoutinePhoneEditor.test.tsx`

- [ ] **Step 1: Write** `DONE is a plain button and SAVE the only filled one` (REORDER on: DONE's `data-variant` is
  `secondary`; the page's only `primary` is SAVE).
- [ ] **Step 2: Run** `npx vitest run src/app/pages/routines/RoutinePhoneEditor.test.tsx` → FAIL; implement; → PASS.
- [ ] **Step 3: Commit** `fix(web): REORDER's DONE is a plain button`.

### Task 16: The session walk end to end

**Files:**
- Create: `server/web/e2e/session.spec.ts` (a 600 × 400 PNG for the upload is made in the test from bytes, never
  downloaded)
- Modify: `server/web/e2e/playwright.config.ts` (the new spec after the walk, both sizes)
- Test: the spec itself

**Interfaces:**
- Consumes: the copy table for every word looked for; the API (`request`) for checks; `runLocalStoreSuite` (Task 5) on
  `openIdbStore`, run in the page.

- [ ] **Step 1: Write** `session.spec.ts` at 1280 and 390 (serial, its own account): `the IndexedDB store passes the
  local store suite in Chromium`; `the dashboard's bar opens Routine B not started`; `two sets logged, the rest counts
  down, +1 MIN adds a minute` (the API holds a session, two sets and `rest.ends_at_ms`); `UNDO SET 2 hides it`; `OTHER
  ROUTINE opens Routine A`; `the pill leads back to the session from Stats`; `a set logged offline survives a reload and
  is sent once` (two online loads fill the service worker, `context.setOffline(true)`, LOG SET, the banner reads "Can't
  reach the server. 1 waiting on this browser.", reload, the set is shown, `setOffline(false)`, the banner goes, the API
  holds exactly one such set); `a set is corrected on the session detail page` (the API holds the old one hidden and a
  new one with `corrects`); `a picture is chosen and saved` (the API holds `picture_upload`; `GET` of it is a JPEG of at
  most 262144 bytes); `the wake lock request throws nothing` (no page error whether Chromium grants it or not).
  Screenshots in `test-results/screens/<size>/` for each mockup state shown.
- [ ] **Step 2: Run** `npm run e2e` → PASS (the existing walk too); compare the screenshots with the mockups at both sizes,
  dark and light; fix what is cut or off.
- [ ] **Step 3: Commit** `test(web): the session walk`.

### Task 17: Docs and the checkpoint

**Files:**
- Create: `docs/features/web-session.md` (the session page, the outbox, corrections, pictures: what it does, rules,
  files, known limits)
- Modify: `docs/features/web-app.md` (pages table: `/session`, `/sessions/:id`; "Data flow": the cache and the outbox;
  "Offline and installing"; "Not here yet"), `docs/features/session.md` (a pointer to the web's port),
  `docs/features/sync.md` ("Server time"), `server/web/docs/README.md` (what lives where), `ARCHITECTURE.md`,
  `server/README.md` (pictures in the database and its backups), `server/web/CHANGELOG.md`, `docs/RESUME.md` (5b done;
  follow-ups: the board drops another variant's logged exercise from its list; the board's HOME storage notice may name
  the web app; the board shows uploads; a refused write has no resend tool; the 15 s refresh goes with 6d's channel)
- Test: the heavy checks

- [ ] **Step 1: Heavy checks**: in `server/`: `cargo test --locked`, `cargo clippy --locked --all-targets -- -D warnings`,
  `cargo fmt --check`; in `server/web/`: `npm run check`, `npm run build`, `npm run test:server`, `npm run e2e`;
  `firmware/tools/test-host.sh -tc='session_record*'`; `server/tools/smoke.sh` through the test queue → all pass.
- [ ] **Step 2: Docs** above; `docs/GLOSSARY.md` checked against every new word on screen.
- [ ] **Step 3: Commit** `docs: logging on the web, plan 5b done`. Merging, the image (`server/tools/docker-build.sh` on a
  clean main) and restarting the real server are the controller's (OWNER-NOTES "Working mode").
- [ ] **Step 4: 👉 Owner** (after the merge and the restart): on the phone over `tailscale serve` (HTTPS), log a set, turn
  on airplane mode, log another, close the tab, open it again, turn airplane mode off: both sets in Stats, once each;
  hear the rest alarm; the screen stays on during a rest.

## Not in this plan

- Plan 6d's channel (6d-2, 6d-5, the stream half of 6d-7) and the board's synced rest end (6d-6); until then the 15 s
  refresh (WS16), and the board's and the phone's `+1 MIN` don't meet.
- Plan 6e's media bar and trigger buttons go on the session page (WS22).
- Firmware: the board shows uploaded pictures; the board keeps another variant's logged exercise in its list (the web
  does); HOME's storage notice may point to the web app.
- A resend or discard tool for refused writes; an edit history of corrections beyond the hidden old set.
