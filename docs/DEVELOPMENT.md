# Development

How to build, test and flash the firmware (`firmware/`, ESP-IDF project `sibyl_os`). Run every command from the repo
root. The tools come from esp32-commute-simple and have been changed here (the port rule, the shared build folder, the
boot version). When this page and the commute project's docs disagree about a command, this page describes this repo's
tool and is the one to follow.

## The port rule

This project's board is **`/dev/cu.usbserial-16`** and no other port is ever flashed, monitored, reset or erased
(CLAUDE.md, "Device"). `firmware/tools/serial_port.sh` enforces it: `read_serial_port` prints that path, or exits 1 when
the port is missing or when `ESPPORT` names any other port. Every port action goes through it. If macOS renumbers the
port after a replug, ask the owner; do not guess. `bash firmware/tools/tests/serial_port_test.sh` tests the rule on a
temp `/dev` (`WORKOUT_DEV_DIR`).

## Toolchain

- ESP-IDF 5.5.1, pinned in `firmware/tools/deps.txt` (line `toolchain-esp-idf`), installed in the main checkout's
  git-ignored `firmware/build/esp/` (`esp-idf/` and `tools/`). `device.sh` uses it read only and checks its version.
  `WORKOUT_ESP_DIR` names another install; the default is `<main checkout>/firmware/build/esp`, so a queue job's fresh
  worktree finds it too.
- `idf.py` builds in `firmware/build/idf/`, so `idf.py fullclean` can never delete `build/esp`, `build/deps` or
  `build/fonts`. The test build (`WORKOUT_TEST_BUILD=1`, `sdkconfig.defaults` plus `sdkconfig.test`) uses
  `firmware/build/device-test/`.
- Registry components are pinned exactly in `firmware/components/board/idf_component.yml` and resolved in the committed
  `firmware/dependencies.lock`; they download into `<main checkout>/firmware/build/esp-component-cache/`.
- Host-test archives (`firmware/tools/deps.txt`) go to `firmware/build/deps/` (`firmware/tools/fetch_deps.sh`); fonts
  to `firmware/build/fonts/`.

## Commands

| Command | What it does |
| --- | --- |
| `firmware/tools/device.sh build` | builds (no port needed); prints the app partition's free space |
| `firmware/tools/device.sh flash` | builds, flashes `/dev/cu.usbserial-16`, keeps the ELF in `device-out/` |
| `firmware/tools/device.sh monitor 20` | resets the board and prints its serial log for 20 s |
| `firmware/tools/device.sh logs` | reads the `log` partition (the event log) and prints it, oldest first |
| `firmware/tools/device.sh coredump` | decodes the last crash from the `coredump` partition |
| `firmware/tools/device.sh backup` | reads the whole 16 MB flash |
| `firmware/tools/device.sh restore <absolute file>` | writes a 16 MB backup back, all but the `journal` partition |
| `firmware/tools/device.sh restore --include-journal <absolute file>` | writes the whole file: the journal is replaced by the backup's |
| `firmware/tools/device.sh journal-init` | once per board: erases the `journal` partition, only when it holds no journal |
| `firmware/tools/device.sh run <steps…>` | one serial session of steps (`firmware/tools/device_run.py`) |
| `firmware/tools/test-host.sh` | host tests with sanitizers, then the tool checks (needs `firmware/tests/host`) |
| `firmware/tools/sim.sh shots` | simulator screenshots (needs `firmware/sim`); `SIM_LIGHT=1` writes the light appearance to `build/sim-shots-light/` |

Setup scenarios (`sim.sh list`): `setup`, `setup.long_name`, `setup.non_latin`, `setup.joining`, `setup.password`,
`setup.password.joining`, `setup.password.wrong` (a refused password returns to its page, TRY AGAIN),
`setup.unusable`, `setup.unusable.retry`, `setup.5ghz`, `setup.5ghz.back`, `setup.offline`. Shoot them with
`firmware/tools/sim.sh shot 'setup*'` (dark) and `SIM_LIGHT=1 firmware/tools/sim.sh shot 'setup*'` (light).

App scenarios: `home*` and `session*` run the real app on a journal in memory holding the demo history (16 weeks up
to Monday 21 December 2026, `demo/demo_training.h`), on Thursday 24 December, 09:41. The list: `docs/features/home.md`
and `session.md`. The tabs' scenarios (`routines*`, `routine_edit*`, `exercise_edit*`, `stats*`, `settings*`, `music*`)
run the same app: `docs/features/{routines,stats,settings,music}.md`.

Sync scenarios (`sim.sh shot '<pattern>'`), all against `demo::DemoSyncServer`, never a real server:

| Scenarios | Shows |
| --- | --- |
| `server*` | Settings → Server: not paired, paired, rejected, the unpair question, the address page, a pull redrawing STATS and ROUTINES |
| `pairing*` | the pairing page: typing, a wrong code, done |
| `home.synced`, `home.waiting`, `home.sync_offline`, `home.sync_stopped` | the status word `SYNCED`, `<n> WAITING`, `OFFLINE`, `SYNC STOPPED` |
| `session.sync_write` | LOG while sync writes the journal |
| `settings.server_row` | the CONNECTIONS row |

## Fonts

The text fonts are Saira (variable font), instanced at wdth 100 and wght 300/400/500 with fontTools. Digits are frozen
to the tabular figures by `firmware/tools/freeze_tnum.py`; each font gets its role's line box from
`firmware/tools/fix_font_metrics.py`. `firmware/tools/make_fonts.sh` runs the whole chain (sources pinned in
`font_deps.txt`, downloaded to `firmware/build/fonts/`); `check_glyphs.py` checks the glyphs. Icon fonts are Material
Symbols Rounded, outline.

Port actions hold the port's lock (`firmware/tools/device_lock.py`), so two jobs never use the board at once.

## The shared test queue

`firmware/tools/queue-device.sh <same arguments>` runs the same job for HEAD in a fresh worktree through the shared
test queue (`~/.claude/skills/caw-orchestrator/scripts/test-queue`, jobs and logs in `/Users/caw/git/.test-queue/`).
Commit first: uncommitted changes are not included. The port is checked before queueing. `build` and `flash` print a
short summary; the full log's path is on the last line. Heavy and exclusive runs from every repo go through the queue.

## Flash and read the boot log

```
firmware/tools/queue-device.sh flash        # builds HEAD, flashes /dev/cu.usbserial-16
firmware/tools/queue-device.sh monitor 60   # resets the board, prints 60 s of its log
```

Small runs (flash, monitor) may go direct from the main checkout: `ESPPORT=/dev/cu.usbserial-16
firmware/tools/device.sh flash` and `… monitor 60` (device.sh still takes the port lock; owner, 2026-12-24). Heavy runs
go through the queue. Never call `idf.py` or esptool against the port.

The serial log shows, in order: the logbook lines, `app: SIBYL SYSTEM OS V<x.y.z>` (the boot heading; the boot screen's
status line shows the same text from `app: boot screen shown` until the app's first screen replaces it), `app: reset
reason: …, crashes in a row N`, the board lines (`board: display 480 x 480 ready`), `app: boot screen shown`,
`app: saved Wi-Fi: NVS network/wifi: none` (or `… N network(s)`, never a name), the journal line, the network driver
line (`hostname SIBYL-xxxx`), `app: app started`, then the boot screen's steps (GLOSSARY "Boot screen";
`app/model/boot_sequence.h`): `app: boot: network searching`, `app: link: joining`, `app: boot: network joining`, the
join lines (`network: connected, address …`, `app: link: up`), `app: boot: network connected`, `app: boot: coefficient
<n> <clear|clouding|clouded>` once the clock is set (or `app: boot: clock skipped`), `app: boot: home` and `app: app:
home`. The Wi-Fi join happens on the boot screen (there is no joining page). No saved network: `app: boot: network not
set up`, `app: boot: wifi setup`, `app: setup step wifi_list` (the owner picks the network and types the password on the
board). A saved network that does not join (10 s searching or 15 s joining): `app: boot: network can't join`, HOME 1 s
later; the network keeps retrying in the background. The log never carries a network name or password.

Boot scenarios (`sim.sh shot 'boot*'`): `boot.scanning`, `boot.clear`, `boot.clear.home`, `boot.clouded`,
`boot.cant_join`, `boot.log_unreadable`, `boot.not_set_up`, `boot.safe_start`; `start_up` checks the shown heading and its placement.

## Muscle map and exercise pictures

`node firmware/tools/make_pictures.mjs` (Node, no packages) runs the drawing code of
`docs/mockups/project/MuscleIcon.dc.html` and `ExercisePicture.dc.html` and writes
`firmware/components/exercises/src/model/muscle_map.inc` and `exercise_pictures.inc`. Run it only when one of those
mockups changes, and commit the `.inc` files. It fails on a colour it can't map or a path command it doesn't know. The
muscle group colours are not generated (`exercises/model/muscle_colours.h`).

## Boot version

`firmware/tools/boot_version.py` (from esp32-music-display) works out the version shown at boot. `device.sh build`
writes the last flashed version, `flash` the next one, and `commit` makes it the flashed one after a successful flash.
Major changes when the number of `firmware/components/*` folders that hold a `CMakeLists.txt` changes, minor when the
number of `.cpp` and `.h` files under `components/` and `main/` changes, else patch; the first flash is `1.0.0`.
State: `<main checkout>/firmware/build/device-out/version.json`. The header,
`firmware/components/ui_kit/src/ui/boot_version.inc`, is git-ignored.

## Tool tests

```
bash firmware/tools/tests/serial_port_test.sh
bash firmware/tools/tests/device_sh_test.sh   # fake ESP-IDF install and esptool.py: no port, no flash
bash firmware/tools/tests/boot_version_test.sh
bash firmware/tools/tests/tools/check_purity_test.sh
python3 -I firmware/tools/tests/tools/device_run_test.py
# the logbook host image comes from firmware/tools/test-host.sh (build/logbook_dump_image.bin); it runs this test too
python3 -I firmware/tools/tests/tools/log_dump_test.py <image>
```

## Flash layout

`firmware/partitions.csv`: nvs, otadata, phy_init, two 5 MB app slots, coredump, `fonts` (0.75 MB: the CJK
fallback's glyph table, `tools/make_cjk_font.py` → `components/ui_kit/src/ui/fonts/font_cjk.bin`, 765 600 of 786 432
bytes, written by every `idf.py flash`; the build and the generator fail when it no longer fits), `journal` (4 MB
LittleFS, the logged sets waiting for the server) and `log` (1 MB event log at `0xf00000`). `fonts` was the empty
`art` (artworks and large tables) until 2026-12-29, renamed at the same offset and size, so the journal and the log
stay as they are; artworks would need room of their own. Only `idf.py flash` writes `fonts` (not `app-flash`, nor
updates over Wi-Fi when they come): the firmware refuses a table whose id is not the one it was built with
(`ui_kit/cjk_table_id.h`) and draws no CJK until `fonts` is flashed (`docs/features/music.md`).

## Safe start

After 3 crashes in a row the firmware starts safe (GLOSSARY "Safe start"): no Wi-Fi, and the app's NVS stores and the
journal are read-only. The one exception is the serial command `erase-user-data`: test builds only, typed by a person,
and it never touches the journal. It erases the app's NVS namespaces past the read-only wrappers, because it is the way
out of a bad stored value. Don't copy it for anything else and don't "fix" it. NVS's own recovery (at start, an NVS with
no free pages or a newer format is erased) does not run in a safe start either: that NVS stays unusable for the run
(logged `nvs: unreadable, not erased (safe start)`), so "Your settings are saved" stays true, and the next normal start
erases it.

## The journal partition

`journal` is a 4 MB LittleFS at `0xb00000` with the logged sets that the server has not confirmed. The firmware mounts
it at `/journal` and formats it only when its first two 4 KB blocks are blank (all `0xFF`), never in a safe start. A
partition that holds other data is left untouched and the journal is unavailable (the boot log says why).

- **`journal-init`, once per board** (a new board, or one that held other data there): it reads the first 8 KB and
  erases the partition only when they hold no LittleFS. It refuses on a journal. If the read fails with `Invalid head
  of packet` (nothing is erased then), run it again with `ESPBAUD=115200`.
- **Recovery:** the boot log says `journal: unavailable` when the partition will not mount; run `journal-init`. It
  refuses whenever it finds a LittleFS: a first format cut by a power loss, but also a real journal that is damaged
  and may still hold sets. Then run `device.sh backup` and keep that file, and only then may the owner erase the
  partition by hand (`esptool.py --chip esp32s3 --port /dev/cu.usbserial-16 erase_region 0xb00000 0x400000`): all it
  held is gone from the board.
- **Restore guard:** `restore` leaves the partition as it is, so sets logged after the backup are not lost.
  `restore --include-journal` overwrites them with the backup's.
- The boot log has one line: `app: journal: <ok|read only|unavailable>, <n> records, <n> skipped, writer <8 hex>,
  <n> ms`.

## Server

`server/` (crate `workoutd`; running it: `server/README.md`). Host toolchain: Homebrew `rustc`/`cargo` 1.100.1. Docker
is Colima; its network is flaky, so the image builds offline from local `rust:1-alpine` and `alpine:3`.

| Command | What it does |
| --- | --- |
| `cargo test --locked` (in `server/`) | the server's tests |
| `cargo clippy --locked --all-targets -- -D warnings` and `cargo fmt --check` (in `server/`) | lint and format |
| `server/tools/vendor.sh` | vendors the crates into `server/vendor/` (git-ignored); rerun after adding a dependency |
| `server/tools/docker-build.sh` | builds the web app, then `sibyl-workoutd:<short sha>` with `--network=none`, prints its tags and size; `:local`, the tag compose runs, comes only from a clean tree at main's commit; needs `npm ci` in `server/web` |
| `server/tools/docker-build-test.sh` | tests that tagging rule in a throwaway repo (no Docker) |
| `server/tools/smoke.sh` | runs HEAD's image (or `IMAGE`) and walks the API, the `db_id` across a restart included (and reads one changes-channel message if `websocat` is installed; that step has never run on this Mac, which has no `websocat`, and is skipped here); ends with `SMOKE OK` |
| `WORKOUT_DATA_DIR=$(mktemp -d) WORKOUT_LISTEN=127.0.0.1:18788 cargo run --locked` (in `server/`) | runs it on the Mac |

The Docker build and the smoke test are heavy runs; they go through the shared test queue (commit first):

```
Q=~/.claude/skills/caw-orchestrator/scripts/test-queue
id=$($Q enqueue --repo <this checkout> --commit HEAD --label server-smoke \
  --setup "server/tools/vendor.sh && (cd server/web && npm ci)" --cmd "server/tools/docker-build.sh && server/tools/smoke.sh")
$Q wait "$id" --tail 40
```

The real local server (the board's; its database is the compose volume `workout-data`):

```
docker compose -f server/compose.yaml up -d            # after the image is built
curl -s http://127.0.0.1:8787/api/v1/health            # "ok":true
```

Never test against it: records are never removed, so a fixture push or a throwaway account stays in the owner's history
and reaches the board. Tests use `smoke.sh` (its own container, volume and port 18787) or `cargo run` on a temp folder.

## Web app

`server/web/` (what it does: `docs/features/web-app.md`; its components and rules: `server/web/docs/README.md`).
Node 26.13 or newer, npm only. Run these in `server/web`:

| Command | What it does |
| --- | --- |
| `npm ci` | the pinned packages |
| `npm run dev` | Vite's dev server; it passes `/api` to `127.0.0.1:18788`. The showcase of the design system is at `/__showcase` |
| `npm run check` | typecheck, lint and tests (jsdom, no browser) |
| `npm run test:server` | builds `workoutd`, runs it on `127.0.0.1:18789` with a temp data folder and tests the API client against it; one run at a time |
| `npm run build` | into `dist/`, which the server embeds, then `scripts/check-dist.ts` |
| `npm run e2e` | the end-to-end walk in headless Chromium (below) |
| `npm run tokens` | after a change to the token source |

### End-to-end walk

`npm run e2e` builds the web app, then `e2e/servers.ts` builds `workoutd` and runs three of it, each with an empty temp
data folder, on `127.0.0.1:18790` (1280 × 900), `127.0.0.1:18791` (390 × 844, mobile) and `127.0.0.1:18792` (the changes
stream, `e2e/stream.spec.ts`: a change made outside an open page shows on it). `e2e/walk.spec.ts` walks
the first two in headless Chromium: first account, every page, one save on every page that writes (checked through the
API and after a reload), log out, a wrong password, log in, and a session the server has ended. The setup token is read
from the server's log and not printed. Screenshots of the visible window land in `test-results/screens/<size>/`
(git-ignored; the next run clears it). Once per machine, and after a Playwright version change:
`npx playwright install chromium`. It is not part of `npm run check`.

The server behind `npm run dev`, from `server/`:

```
WORKOUT_DATA_DIR=$(mktemp -d) WORKOUT_LISTEN=127.0.0.1:18788 cargo run --locked
```

An empty data folder has no account: the page asks for the SETUP TOKEN that this run prints. Never point it at the
owner's server or its data (port 8787, above).

Browsers: never the chrome-devtools MCP, and never `open <url>` into the owner's Chrome or Safari. Orca's built-in
browser (through the `orca` CLI) and Playwright are allowed (CLAUDE.md).
