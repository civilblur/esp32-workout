# server

The sync server `workoutd` and its web app: one Docker container on the home network. Built: store, seed data,
accounts, pairing, sync API, web writes, stats data points, daily backups, and the web app (`web/dist`, embedded in the
binary; without a build, a placeholder page). What the web app does: `docs/features/web-app.md`.

Rust (owner, 2026-12-24): axum, serde, rusqlite (SQLite bundled); the web app in React + TypeScript (owner,
2026-12-24), embedded in the binary. Design spec → "Server". API contract: `protocol/README.md`.

| Folder | What |
| --- | --- |
| `src/` | The `workoutd` crate: the kernel, the HTTP adapter `api/` and the feature slices `slices/` (each owns its tables; `ARCHITECTURE.md`, "Server modules") |
| `migrations/` | SQL schema migrations |
| `tests/` | `cargo test` integration tests |
| `tools/` | `vendor.sh`, `docker-build.sh`, `smoke.sh` |
| `docker/` | The cargo config used inside the image build |
| `web/` | The web app (React + TypeScript, Vite; built with the `new-component-framework` skill) |

## Run

From the repo root:

```
server/tools/vendor.sh
(cd server/web && npm ci)             # the web app's packages
server/tools/docker-build.sh          # on a clean main: builds the web app, then the image with the network off; never `compose build`
docker compose -f server/compose.yaml up -d
```

The build tags `sibyl-workoutd:<short sha>`. `sibyl-workoutd:local`, the tag compose runs, comes only from a clean
tree at main's commit.

A change of the seed (`protocol/README.md` "Seed data") ships with the server: restart the server with the new
image before the board is flashed, or with it, never after.

The container `server-workoutd-1` (service `workoutd`) listens on port 8787 and restarts unless stopped. It runs as uid 10001.

Plain HTTP on the LAN by design (the board can't do TLS here); for remote use go through Tailscale, which encrypts the
link.

| Env var | Default | What |
| --- | --- | --- |
| `WORKOUT_DATA_DIR` | `/data` | Database and backups (compose volume `workout-data`) |
| `WORKOUT_LISTEN` | `0.0.0.0:8787` | Address and port |
| `WORKOUTD_SETUP_TOKEN` | made at start | The one-time setup token, at least 16 characters (a shorter one is ignored); compose passes it through from your shell |
| `WORKOUTD_PUBLIC_URL` | none | This server's address on the network, as the device has it (`http://192.168.8.178:8787`): where Home Assistant's media player fetches the rest alarm sound for the web's SEND TEST. Unset: that SEND TEST says to set it. Loopback, `localhost`, a login, a path or a query is refused at start (logged, ignored). Never taken from a request's `Host` |

## Data and backups

`<data>/workout.db` (SQLite, WAL). On start and every 24 h the server copies it to
`<data>/backup/workout-YYYY-MM-DD.db` (UTC date) and keeps the 7 newest, removing the oldest first. **The first copy
of a day stays**: a second backup on the same day (a restart, say) keeps it, so a restart after wrong data was written
never replaces the day's good copy (the log says `backup skipped: workout-<day>.db is kept; later changes are in the
change log`). It copies only when something changed since the newest backup, so the 7 are 7 different states: it
compares the database with that file itself (opened read-only), and makes a copy when there is none or it cannot be
read. Bookkeeping does not count as a change: web sessions (logins, logouts, expired ones removed), a device's
last-seen time, an MCP token's last-used time, the time Home Assistant options were last sent (the options themselves
count), and the database id. The log says `backup written: <path>` or `backup skipped: nothing changed since <name>`. A
failed backup is logged and the server keeps running.

**The change log.** Every change the server commits is first written to `<data>/changes/<log id>/<YYYY-MM-DD>.jsonl`
(one line per change, `fsync`ed before the database commits): a board's record versions, web and MCP edits, pictures,
accounts, devices, MCP tokens and the Home Assistant options. A restore replays it on top of a copy, so nothing written
since the copy is lost. It holds what the database holds: password, device and token **hashes**, never a password or a
token, and picture bytes. It is kept as long as the oldest daily backup needs it (pruned with the backups; today's file
always stays). **A copy taken elsewhere needs `changes/` beside `backup/`**: a copy without its log restores only as it
was.

Each log folder also holds a `GENERATION` file: the logs' order (1, then one more for each new log), never the clock.
A new log is built in `changes/.new-<id>/` and renamed into place, so a power cut while a log starts leaves only a
`.new-…` folder, which nothing reads and the next start removes. **The server always starts beside a log folder it
cannot read** (no readable `GENERATION`, after a remote copy brought one back without it, say): it numbers its new log
past the others, names that folder in it, and says `change log folder <name> has no readable generation:
quarantined …`. Writes go on as usual. Only a restore while the live database cannot be read needs the order of logs:
it then counts every copy as not covered (`--no-replay` only) until that folder is moved out of `changes/`. A disk too
full for the start's own `void` entry does not stop the server either: reads and pulls work, and writes fail until the
disk has room.

**The server lock.** The running server holds `<data>/workoutd.lock`. A restore and a downgrade take it too, so they
refuse while the server runs ("the server is running: stop it first"), and a second server on the same data folder
refuses to start.

Directories are 0700 and files 0600; files already there are tightened at start, and the server refuses to start if
one cannot be. A directory it cannot chmod is accepted only when it belongs to the server's user or root and nobody
else can write into it. The backups and the change log are in the same volume as the database: copy `backup/` and
`changes/` elsewhere to survive a lost disk.

Uploaded exercise pictures (at most 64 MiB in all) are in the database, not in files, so every backup carries them and a
restore brings them back. None is ever deleted.

## Home Assistant

The web app's Home Assistant goes through the server's own login (`docs/features/web-home-assistant.md`). Nothing on the
device depends on it.

**Session file.** The login is kept in `<data>/home-assistant.json` (0600): URL, user name and tokens, never a
password. It is outside the database and its backups, so a restore neither carries nor brings back a login. LOG OUT
erases it and revokes the refresh token at Home Assistant (best effort). The token is also listed in your Home Assistant
profile under `http://sibyl-workoutd.local/`, where you can revoke it too. A copy of the whole data folder (as under
"Restore") holds this file: delete it from the copy.

**Env login (optional).** Instead of typing the login in the web app, put it in `server/.env`, which compose reads if
it is there. It is git-ignored; never commit it.

```
WORKOUTD_HA_URL=http://192.168.1.20:8123
WORKOUTD_HA_USERNAME=<user name>
WORKOUTD_HA_PASSWORD=<password>
```

All three, or none. Put a value holding `$` or `#` in single quotes. Apply a change with
`docker compose -f server/compose.yaml up -d` (`restart` does not read the file again). Settings → HOME ASSISTANT then
says the login is the server's, with no log out. A user with two-factor login can't be used here. To use another
account without changing the file, SWITCH USER in Settings: that web login wins over the env login, also
after a restart, until its LOG OUT, which goes back to the env login. A refused login is not tried again until the
server restarts or TRY AGAIN; an unreachable Home Assistant is retried.

**Use the IP address.** Inside Docker on the Mac, `homeassistant.local` may not resolve (multicast doesn't reach the
container): give the address, such as `http://192.168.1.20:8123`.

## Restore

### Bring back a damaged or lost database

From the repo root, list the copies (newest first, with their size, what they hold and whether the change log covers
them):

```
server/tools/restore.sh
```

Then restore one by its day (or any name the list shows):

```
server/tools/restore.sh 2026-12-29
```

It asks `Restore 2026-12-29? The server stops for it. [y/N]` (`--yes` skips that), stops the service, restores, starts
it again and waits for it to answer. What comes back: the copy, then **every change written since it**, replayed from
the change log, so nothing the web app, MCP or the board sent is lost. The board keeps every record it wrote and sends
them all again by itself anyway (it notices the restored database by its new id). **Every web login ends**: log in
again. The summary lists the accounts, devices and MCP tokens now live.

**`--no-replay`** restores the copy as it was, keeping only what a board, a picture, an account, a device, an MCP token,
the Home Assistant options and every logged set and session brought since, and every record the web or MCP made since
(as first made, so a set never names a missing exercise): the other web and MCP edits since the copy (of exercises,
routines, settings, rotation, … the copy holds) do not come back, and the board and open browsers may still show some
of them. A new change log starts there.

**A copy the change log does not cover** (older than the log, or from another log) restores only with `--no-replay`,
as it was. Then every MCP token ends (make new ones), and an account removed, a password changed or a device revoked
since that copy is back as it was: check the accounts and devices the summary lists (revoke a device again; pair one
paired since). The summary also says how many records the replaced database had changed after the copy: they are not
in the restored one, only in its safety copy.

**A replay that fails changes nothing**: the restore stops before the swap (exit 2), prints each change that could not
be replayed, and leaves the live database as it was. `--accept-partial` restores anyway without those changes (exit 3);
they stay in the log and in the safety copy.

### Undo a restore

Every restore first keeps the database it replaces as `backup/workout-before-restore-<stamp>.db` (the summary names
it). Restore that copy to go back:

```
server/tools/restore.sh before-restore-20261230T201500Z --no-replay
```

After a default restore that brings everything back. **After a `--no-replay` restore it does not**: that restore
started a new change log, so the copy before it belongs to the old log and is not covered. Undoing then brings that
database back as it was (every set in it is there), but every MCP token ends, and what was written between the two
restores (web and MCP edits, sets) is only in the safety copy the undo itself makes.

### Safety copies

Copies before a restore, after a restore without replay (`workout-after-restore-<stamp>.db`) and before a migration
(`workout-pre-v<N>-<day>.db`) are never pruned. When the live database could not be read, its files are kept as they
were in `backup/damaged-<stamp>/`. The list shows their sizes; remove one you no longer need with:

```
server/tools/restore.sh --remove before-restore-20261230T201500Z
```

### The plain binary

Without Docker, give the binary and the data folder. The script then never stops or starts the server: stop it
yourself first (the restore refuses while it runs), and start it again after.

```
server/tools/restore.sh --binary ./workoutd --data ./data                          # list
server/tools/restore.sh --binary ./workoutd --data ./data 2026-12-29 --url http://127.0.0.1:8787
```

With `--url` it waits up to 120 s for the server to answer. The same commands are `workoutd --list-backups`,
`workoutd --restore <copy> [--no-replay] [--accept-partial]` and `workoutd --remove-copy <name>`, with
`WORKOUT_DATA_DIR` set.

### What the tool does

1. Refuses while the server runs, when the copy is missing or damaged, when the change log cannot be read, when it is
   run as another user than the data folder's (in Docker the script runs it as the server's user), or when the log does
   not cover the copy without `--no-replay`. Nothing changes then.
2. Makes the safety copy first, inside the volume (`backup/`), never in the repo.
3. Builds the restored database beside the live one, replays the change log on it through the server's own code, and
   only then swaps it in with one rename. Every file is made by the server's own binary as the server's user (in
   Docker, uid 10001), so nothing is copied by hand and the server can open what it gets.
4. In Docker, starts the service again (with `--binary`, start it yourself). That start backs up as on every start, and
   **today's copy stays as it was** (the first copy of a day is kept), so a restore of an older copy never overwrites
   today's.

If the data folder cannot be synced after the swap, the restore is still done and says so with a warning: a power cut
right then could undo it, so check the disk and look at the server's data.

Exit codes: 0 restored, 1 refused (also: no answer to the question without `--yes`), 2 failed before the swap
(nothing changed), 3 restored with changes left out (`--accept-partial`; the `restored` entry in the log names them),
4 the server did not answer after the restore.

### Back to an older server (nothing lost)

A server that brings a new database version copies the database first, to
`/data/backup/workout-pre-v<N>-<YYYY-MM-DD>.db` (never pruned). To go back to the server before it, keep the
database and take it down instead: every record, set and account stays. Version 4 (the change log) goes back to 3, or
to 2 (before MCP tokens; the steps run in one transaction). **Always before starting the older image**: an older image
refuses a version-4 database ("database is version 4, this server knows up to 3") and, under compose's
`unless-stopped`, restarts again and again. From the repo root:

```
docker compose -f server/compose.yaml stop workoutd
docker compose -f server/compose.yaml run --rm --no-deps workoutd --downgrade-to 3   # with the current image
git checkout <older commit> && server/tools/docker-build.sh
docker compose -f server/compose.yaml up -d
```

The downgrade runs with the image that knows version 4, before the older one is built into the same tag. It refuses
(and changes nothing) while the server runs, or unless the database is above the version asked. Going to 2 also ends
the MCP tokens.

## First account

Open `http://<server>:8787`: while no account exists the page asks for a user name, a password and the SETUP TOKEN.
The server prints `setup token: …` once per start while no account exists
(`docker compose -f server/compose.yaml logs workoutd`). More accounts: Settings → ACCOUNTS.

Without a browser, curl does the same:

```
curl -c cookies.txt -H 'content-type: application/json' \
  -d '{"username":"<name>","password":"<password>","setup_token":"<token>"}' http://<server>:8787/api/v1/setup
```

## Pairing a device

A logged-in user asks for a code (6 digits, 10 minutes, single use); the device sends it and gets its token. In the
web app: Settings → DEVICES → PAIR A DEVICE, and REMOVE revokes one. With curl:

```
curl -b cookies.txt -X POST http://<server>:8787/api/v1/pairing-codes      # {"code":"…","expires_at_ms":…}
```

The device then calls `POST /api/v1/pair` with `{"code","name"}`. List and revoke devices with `GET /api/v1/devices` and
`DELETE /api/v1/devices/{id}`.

## Connecting an assistant (MCP)

An AI assistant (Claude Code, or another MCP client that sends a fixed `Authorization` header) reads and writes the
training records through the MCP endpoint, `http://<server>:8787/mcp` (`protocol/README.md` "MCP endpoint"):

1. In the web app: Settings → MCP TOKENS → NEW TOKEN, a name ("Claude Code"). The token is shown once: copy it.
2. In Claude Code:

   ```
   claude mcp add --transport http workout http://<server>:8787/mcp --header "Authorization: Bearer <token>"
   ```

   The command holds the token: pasted into a terminal it stays in the shell history (and Claude Code keeps it in
   `~/.claude.json`). Settings shows the command filled in, with COPY COMMAND.

The assistant sees the exercises, routines, sessions, settings and stats, and can log and correct sets, hide or show
records and save exercises, routines and the rotation, with the same rules as the web app (a stale change is refused,
a logged set is never lost). It never reaches accounts, devices, Home Assistant or the tokens. REMOVE in Settings cuts
it off at once; removing the account that made a token, or changing its password, ends the token too.

Plain HTTP, as for the board: use it on the home network, and Tailscale from away. claude.ai's remote connectors
(internet, OAuth) are not supported.

## Test

```
cd server
cargo test --locked
cargo clippy --locked --all-targets -- -D warnings
cargo fmt --check
```

The web app, in `server/web` (after `npm ci`; more in `docs/DEVELOPMENT.md`, "Web app"):

```
npm run check          # typecheck, lint, tests
npm run test:server    # the API client against a real workoutd on 127.0.0.1:18789, temp data folder
npm run build          # into web/dist, then scripts/check-dist.ts
```

Host builds use the normal cargo registry with `--locked` (R2): `vendor/` is not needed. `tools/vendor.sh` makes the
git-ignored `vendor/` for the offline Docker build (R1); rerun it after adding a dependency. The toolchain is the
Homebrew `rustc`/`cargo` 1.100.1 with `rust-version = "1.100"`, no `rust-toolchain.toml` (R3).

`server/tools/smoke.sh` runs the built image as `workoutd-smoke` on `127.0.0.1:18787` with its own volume, walks setup,
pairing, sync, the database id, stats, a restart and the backup, then removes both (needs curl and jq). Run it through the shared test
queue (`docs/DEVELOPMENT.md`, "Server").
