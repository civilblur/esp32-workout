# Home Assistant on the web

The web app's Home Assistant: media controls, trigger buttons and the pickers for the Home Assistant settings, through
the server's own login (plan 6e; spec `docs/superpowers/specs/2026-12-25-home-assistant-design.md` → "6e"). The device
has its own login and never uses this one (`home_assistant.md`). Terms: GLOSSARY "Web Home Assistant login", "Home
Assistant status", "Web media bar", "More music controls", "Trigger button", "Workout music". Wire rules:
`protocol/README.md` ("Home Assistant login", "Home Assistant options and actions", "Changes channel").

The device never depends on any of this (D3): it talks to Home Assistant directly, and keeps working with the server
down or logged out here.

## What it does

- **Log in** (Settings → HOME ASSISTANT): URL, USER NAME and password, LOG IN; TWO-FACTOR CODE and VERIFY only when
  Home Assistant asks. A bare host gets `http://` and `:8123`. LOG OUT asks first: it stops music and trigger buttons
  in the web app for everyone, and the choices are kept.
- **Env login**: the login can instead come from the server's settings (`server/README.md`, "Home Assistant"). LOGIN then
  says "Server settings", with no LOG OUT, and SWITCH USER opens the login form under it, its URL filled in (refused for
  a reason only the server's settings fix, the form is open at once). A login made there (a web login) takes the env
  login's place, also after a restart: LOGIN says "Web app", and its LOG OUT ("Go back to the server's settings login?",
  naming the env login's user) goes back to the env login (owner 2026-12-28).
- **Pick** MEDIA PLAYER, PLAYBACK CONTROL and VOLUME CONTROL (a row of their own; GLOSSARY "Media entities": what the
  bar shows, where play/pause, next and previous go, where the volume goes; the last two empty read "Same as media
  player", None with no media player), NOTIFY ACTION, REFERENCE LIGHT, PRESENCE SENSOR, set REFERENCE MAX and REST
  ALARM ON HOME ASSISTANT (with SPEAKER, its ALARM SPEAKERS beside it). The lists can be searched; UPDATE LISTS fetches them again. SAVE writes the `ha_settings` record,
  the one the device reads. Logged out, a picker shows the stored name.
- **Trigger buttons**: LABEL, RUNS (a script, scene, automation or button), WORKOUT MUSIC, ×, ADD TRIGGER BUTTON and
  "Play workout music when a session starts". They are `trigger` records, the device's own buttons (`triggers.md`).
  The web only saves that last option; the device is what runs the music by itself.
- **The HA rest alarm on SPEAKER**: every ALARM SPEAKER (ticked in one list with a checkbox on each row, at most 8;
  none: the media player; owner 2026-12-29) plays TRAINING's
  REST ALARM sound for ALARM STOPS AFTER (no
  voice, no text-to-speech; owner 2026-12-28). REST ALARM Off: the line says to pick a sound. The alarm at a rest's
  end is the device's (GLOSSARY "Rest alarm on Home Assistant"). SEND TEST (SPEAKER, connected, nothing missing)
  plays the sound on every ALARM SPEAKER (else the MEDIA PLAYER) now, with the choices as edited, through the server's login
  (`POST /api/v1/ha/rest-alarm-test`, one per 3 s), for 3 s (never longer than ALARM STOPS AFTER; owner 2026-12-29: a
  short test); then STOP TEST for those 3 s, which stops it on them all
  (`POST /api/v1/ha/rest-alarm-test/stop`) and says `Stopped.` (GLOSSARY "Stop test"). The player fetches the sound from the server's
  `WORKOUTD_PUBLIC_URL` (`server/README.md`; never the request's Host); unset, SEND TEST says to set it.
- **The media bar**: previous, play/pause ringed by the track position, next, the song and artist, volume and the
  trigger buttons. The song and state are the MEDIA PLAYER's; play/pause, next and previous go to the PLAYBACK
  CONTROL, the volume to the VOLUME CONTROL, whose level it shows. It shows only what Home Assistant reports. A trigger tap says Sending…, Done or why it failed.

| Width | Where the bar is |
| --- | --- |
| Phone (below 600 px) | In the tab bar's place, on the session page (a routine open, before its first set too), with a media player chosen |
| Tablet (600–1279 px) | While a session runs, and on the session page; above the tab bar or at the foot beside the menu rail |
| Desktop (from 1280 px) | Always, at the window's foot |

On the session page as soon as a routine is open, as the board's session screen (owner 2026-12-29: "display when
you're inside a routine like how you already show it even before a logged set on the board version").

Tablet and desktop show no bar while neither a media player nor a trigger button is stored (R19). What doesn't fit
beside the song goes into More music controls (⋯).

## How it works

- **Login** (`server/src/slices/home_assistant/login.rs`): Home Assistant's login flow with client id `http://sibyl-workoutd.local/` and
  the code exchange. The flow id stays on the server, tied to the web session that started it; one login at a time, and
  a code must come within 5 minutes.
- **Session file**: `<data>/home-assistant.json` holds the URL, user name, tokens and which login made it (`made_by`:
  `web` or `env`; a file from before reads as `env`) (`server/README.md`).
- **Which login wins**: a web login's file is always used. The env login runs only while none is saved: at start (with
  no file of the same Home Assistant and user), after LOG OUT of a web login, and after a revocation. It never
  overwrites a web login's file: the check and the write are one step under the file lock, and its tokens are then
  revoked. A web login saved while the env login waits out its backoff stops it at once. A request to run it while it
  runs has it run once more when it ends, so none is lost; two requests close together start one run. After a refusal
  only the server's settings fix (any `env_error` but `ha_unreachable`, `ha_refused`, `save_failed`) it is not run
  again, not after a web login's LOG OUT or revocation either: the refusal is kept (hidden while the web login is in
  use) and shows again with `logged_out`, until a restart. Meanwhile `env_login_blocked` says so, and the web
  login's LOG OUT dialog says the server stays logged out until someone logs in here, or the settings are fixed and it
  restarts.
- **Connection task** (`ha/client.rs`): one WebSocket. It connects at server start with a session file and after every
  login, pings every 30 s, and subscribes only to the `ha_settings` media player and, when it is another entity, its
  volume control (again after each reconnect and record change). The playback control is never watched: the bar
  shows nothing of it.
- **Refresh and backoff**: the access token is refreshed 60 s before it expires and on a 401. A lost connection is
  tried again after 1, 2, 4 … 30 s.
- **TRY AGAIN** (`POST /api/v1/ha/retry`): Settings → HOME ASSISTANT offers it while `unreachable` or the env login
  failed with `ha_unreachable`, `save_failed` or `ha_refused` (the other refusals need the server's settings changed,
  and a wrong login tried again only brings Home Assistant's IP ban nearer). The server tries now and resets the
  backoff: the env login runs at once (again after a refusal), or the connection task connects at once. At most one
  try per 5 s, none while one runs. The button shows TRYING… until that try ended, then the status is read again; still away, the line under
  it says `Tried again at 19:04. Still not connected`.
- **Revocation**: only `invalid_grant` or `access_denied` on a refresh erases the session (`logged_out`; the env login
  then runs once more, after a web login's revocation too). Any other failure, a proxy's 403 page too, keeps it (`unreachable`).
- **Live state**: the changes channel carries `ha_status` and the media player's `ha_state` (and the volume
  control's, when another), to web streams only. A stream that opens gets them at once.
- **Lists** (`ha/options.rs`): read from Home Assistant, cached 60 s per login, only while connected.
- **Allowlist** (`ha/actions.rs`): the server makes only these calls.

| On | Calls |
| --- | --- |
| `media_player.*` | `media_play_pause`, `media_next_track`, `media_previous_track`, `volume_set` |
| `script.*`, `scene.*` | `turn_on` |
| `automation.*` | `automation.trigger` |
| `button.*`, `input_button.*` | `press` |

## When something fails

| Case | What the screen says |
| --- | --- |
| Address unreadable | `Type an address such as 192.168.1.20` |
| Home Assistant not reachable at login | `Can't reach Home Assistant`; for a `.local` name, to try its IP address |
| Certificate not trusted | `Home Assistant's certificate isn't trusted` |
| Wrong password, user not allowed | `Wrong user name or password`, `User isn't allowed to log in` |
| Wrong two-factor code | `Wrong code` (type it again) |
| Code too late | `Login took too long. Try again` |
| Session file not written | `Login not saved. Try again` |
| Session file not erased | `Logged out. The saved login couldn't be erased` (the token is revoked all the same) |
| Env login refused | Settings: why, and what to change on the server. Bar: `The server can't log in to Home Assistant` |
| Logged out | `Log in to Home Assistant first` |
| Home Assistant away | The bar's controls are off, `Can't reach Home Assistant` |
| Home Assistant refuses a tap | `Home Assistant couldn't run it` |
| The server is away | `Can't reach the server` |

The bar's off notices link to Settings → HOME ASSISTANT. An env login that Home Assistant refuses (or that asks for a
two-factor code) is not tried again until the server restarts or TRY AGAIN; `ha_unreachable` is retried.

## Security

- Tokens live only in the session file (0600), outside the database, so no backup or restore carries them. No reply,
  log line or error body holds a token, a password or a code.
- A typed password is sent to Home Assistant and dropped. (The env login's stays in `server/.env`.)
- Only the allowlist's calls reach Home Assistant, so a stolen web session can't unlock a door through the server.
- Every `/api/v1/ha*` route takes a web session only; a device token gets 401. The session is checked again before an
  action is sent and before a list is returned.
- The server is plain HTTP on the LAN (`server/README.md`): a password typed here crosses the network as it is unless
  the page is reached through HTTPS or Tailscale.

## Rulings, briefly

- Refusals are never retried in a loop; only an unreachable Home Assistant is (R1, R13).
- With the env login set, the web can log in as another user, and that web login wins until its LOG OUT, which goes back
  to the env login (owner 2026-12-28; R10 was "neither log in nor out"). An env login's session file of another URL or
  user is erased first (R15); a web login's never is.
- A login URL holding a user name or password is refused (R9).
- Live state is the chosen media player's and volume control's only (R26), in web frames of at most 1 KiB (R24).
- The bar lives in the app's shell, placed by width, not on the Dashboard (R6, R19, R30).

## Files

`server/src/slices/home_assistant/`, `server/src/api/ha.rs`; in `server/web/src/`: `api/ha.ts`, `model/useHaLive.ts`,
`app/haStatus.tsx`, `app/pages/settings/HomeAssistantSection.tsx`, `app/pages/settings/HaLogin.tsx`, `SbMediaBar` (composites). Tests: `server/tests/`,
beside each web file, and `e2e/ha.spec.ts` (Home Assistant mocked in the page).
