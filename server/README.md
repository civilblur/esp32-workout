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
`<data>/backup/workout-YYYY-MM-DD.db` (UTC date; a second copy on one day replaces that day's) and keeps the 7 newest,
removing the oldest first. It copies only when something changed since the newest backup, so the 7 are 7 different
states: it compares the database with that file itself (opened read-only), and makes a copy when there is none or it
cannot be read. Bookkeeping does not count as a change: web sessions (logins, logouts, expired ones removed), a
device's last-seen time, and the time Home Assistant options were last sent (the options themselves count), and the
database id. The log says `backup written: <path>` or `backup skipped: nothing changed since <name>`. A failed backup
is logged and the server keeps running. Directories are 0700 and files 0600; files already there are tightened at start, and the server refuses to
start if one cannot be. A directory it cannot chmod is accepted only when it belongs to the server's user or root and
nobody else can write into it. The backups are in the same volume as the database: copy them elsewhere
to survive a lost disk.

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

### Back to an older server (nothing lost)

A server that brings a new database version copies the database first, to
`/data/backup/workout-pre-v<N>-<YYYY-MM-DD>.db` (never pruned). To go back to the server before it, keep the
database and take it down a version instead: every record, set and account stays. Version 3 (MCP tokens) goes back
to 2, in this order, from the repo root:

```
docker compose -f server/compose.yaml stop workoutd
docker compose -f server/compose.yaml run --rm --no-deps workoutd --downgrade-to 2   # with the current image
git checkout <older commit> && server/tools/docker-build.sh
docker compose -f server/compose.yaml up -d
```

The downgrade runs with the image that knows version 3, before the older one is built into the same tag. It
refuses (and changes nothing) unless the database is at version 3. The MCP tokens are gone after it.

### From a backup (a damaged database only)

A restore loses what was synced since the copy (the board has dropped those sets from its journal), so use it only
for a damaged file. A backup is a whole database. From the repo root, with the date of the copy you want:

```
docker compose -f server/compose.yaml stop workoutd
docker compose -f server/compose.yaml run --rm --no-deps --entrypoint sh workoutd -c \
  'ls /data/backup'                                             # the copies there are
docker compose -f server/compose.yaml run --rm --no-deps --entrypoint sh workoutd -c \
  'umask 077 && rm -f /data/workout.db-wal /data/workout.db-shm /data/workout.db-journal &&
   cp /data/backup/workout-YYYY-MM-DD.db /data/workout.db'
docker compose -f server/compose.yaml start workoutd
```

This overwrites the current database. To keep it, first copy it out with
`docker compose -f server/compose.yaml cp workoutd:/data ./data-before-restore`, after the `stop`. Remove the
`-wal` file as above: left behind, it would be replayed over the restored copy.

Devices notice a restored copy by its `db_id` and send their journals again by themselves: a backup copy holds no
`db_id`, so the server makes a new one when it opens it. A copy you made by hand (`data-before-restore`) keeps the old
one: before copying it back in, run `sqlite3 data-before-restore/workout.db "DELETE FROM meta WHERE key = 'db_id'"` on
the Mac (macOS ships `sqlite3`).

Also check accounts and devices: whatever changed after the backup is undone, so a device revoked since then is
accepted again (revoke it again) and one paired since then has to be paired again.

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
