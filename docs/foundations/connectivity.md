# Connectivity

How a board that runs for weeks stays on Wi-Fi, talks to Home Assistant and other HTTP services, and shows the truth
when it cannot. Networks drop, routers restart, servers update and refuse logins, and every reply can be late, huge or
wrong. These rules cover joining and rejoining Wi-Fi, the device's name, Home Assistant's login, discovery, live state
and service calls, what that state cannot tell you, other HTTP services, Bluetooth's cost, and the offline look. Where
network memory goes is in [memory.md](memory.md); which core network tasks run on is in [rendering.md](rendering.md);
worker tasks are in [architecture.md](architecture.md); where credentials go, and who may receive them, is in
[security.md](security.md).

## Rules

### Remember several networks, and save one only after it joined

Keep a short list of saved networks (newest first, one per name, a fixed limit). Save a network, with the password it
joined with, only once it has really connected and got an address, never on a typed password alone. At start and
after a drop, scan once, then try the saved networks that were found, strongest first; if the scan also saw a hidden
network, try the saved ones that were not found as well. Let the user turn Wi-Fi off, and store that choice. Keep the
credentials in your own storage and tell the driver to keep its copy in RAM only
(`esp_wifi_set_storage(WIFI_STORAGE_RAM)`).

**Why:** a board moves between rooms, homes and phone hotspots. A password saved before it worked fills the list with
typos. The driver's own NVS copy is a second place a password lives, out of your control.

**Mistake it prevents:** a board that keeps trying a mistyped password at every start, or a hidden network that is
never tried because it never shows in a scan by name.

### Retry forever with a capped backoff, and treat a failed handshake on a known network as a failed join

Every connection (Wi-Fi, the server's WebSocket, a sync) retries with an exponential backoff capped at a value that
still feels responsive (1 s, 2 s, 4 s … then 30 s), and never stops by itself on a device that runs unattended. Only
a manual join with a new password stops at the first authentication failure and says "wrong password". For a network
that has joined before, an authentication failure or handshake timeout counts as any failed join and is tried again in
the next round. Give pending retries a generation number, so a newer join, a forget or Wi-Fi off drops the old ones.

**Why:** during a router reboot or after a power cut, the handshake times out and the driver reports it as an
authentication failure. A board that believes it has kept the wrong password for good never comes back.

**Mistake it prevents:** a board with one saved network that stops joining for good after a power cut, until someone
types the same password again.

### Name the device from its MAC, and set the hostname before the driver starts

Give each board a default name with a short id from its factory MAC (the last two bytes as four hex digits), let the
user change it, clean it to what a hostname allows (letters, digits, hyphens, a length limit), and use it as the Wi-Fi
hostname. Set the hostname on the network interface before the driver starts, and keep the last name set so a change
made earlier in boot is not lost.

**Why:** several identical boards on one network are told apart in the router and in logs only by name. The MAC is
unique and readable without burning anything.

**Mistake it prevents:** every board showing up as `espressif` in the router, or a chosen name that never applies
because it was set before the interface existed.

### Start network work only once the link is up, and resume at once when it returns

Start the server connection, time sync and syncs on the first "connected with an address" event, not at boot. While
the link is down, scheduled network work waits without counting as a failure. When the link comes back after a
network failure, run the waiting work at once rather than waiting out its backoff. Queue requests made before the
link is up and send them when it is.

**Why:** at boot Wi-Fi takes seconds to join. Work started before it fails, is counted as a server failure, and then
waits minutes of backoff after the network is already fine.

**Mistake it prevents:** a first sync that fails before Wi-Fi is up and then waits its full retry delay, or a board
that marks a healthy server as broken every time the router restarts.

### Log in to Home Assistant with its login flow, keep only tokens, and log out only on its own refusal

Use Home Assistant's own login flow (`/auth/login_flow`, a two-factor step when it asks, then the code exchange at
`/auth/token`) and keep the refresh and access tokens, never the password. Refresh the access token shortly before it
expires and after any 401, one refresh at a time. Erase the session only when Home Assistant itself refuses the
refresh (`invalid_grant`, `access_denied`); any other refusal (a proxy, a firewall page, an IP ban) keeps the session
and retries with the backoff. If the WebSocket says `auth_invalid` again right after a fresh token, go to the backoff
instead of refreshing in a loop.

**Why:** a 400, 401 or 403 can come from anything between the board and Home Assistant. A tight loop of rejected logins
is exactly what Home Assistant's IP ban counts.

**Mistake it prevents:** a board that logs itself out (and needs a person to log in again) because a reverse proxy
answered once, or a board that gets its own address banned by retrying a rejected token without a pause.

### Use mDNS discovery to fill in the address, never to decide it

Look for Home Assistant on the local network over mDNS (`_home-assistant._tcp`, a query of a few seconds) and use the
TXT record's `internal_url` (else `base_url`) to fill in the login form's address. The user still sees and confirms
it, and the stored address is what they confirmed. Normalise a typed address (add the scheme and default port, drop a
trailing slash) and reject other schemes.

**Why:** discovery saves typing an IP on a touchscreen keyboard, but it can find nothing, find the wrong instance, or
find an address the board cannot reach.

**Mistake it prevents:** a board that silently connects to whichever server answered first, or a login form that
stays empty because nothing answered the query.

### Subscribe only to what you show, keep the socket alive with pings, and subscribe again after every reconnect

Subscribe to the entities the screens need, in one subscription that names them, and send it again after every
reconnect: a new socket has no subscriptions. Send WebSocket pings on a fixed interval with a pong timeout, so a dead
link is noticed in under a minute rather than at the next failed write. Give the socket a network timeout. Cap the
size of one message, check there is room for it before keeping it, and parse each message once.

**Why:** a half-open TCP connection looks alive until something is sent. Subscribing to everything brings every
sensor's change through the board's scarce memory, many times a second in a busy home.

**Mistake it prevents:** a screen frozen on old state for hours because the socket died silently, or a board that
churns memory on events for entities it never shows.

### Show what Home Assistant reports, not what you asked for

Send a service call only while connected; otherwise fail it at once and say so. Fail calls still waiting when the
socket stops. Let every control follow the reported state, never the tap: a play button shows "pause" only once Home
Assistant reports playing. Recognise your own command's echo by a short quiet window after you send it, and treat the
state sent again after a reconnect the same way.

**Why:** the device being controlled may refuse, be off, or take seconds. A button that flips on tap lies whenever
the command fails, and an echo taken for a change from outside triggers reactions meant for someone else's action.

**Mistake it prevents:** a play button showing "pause" while nothing plays, or a "changed elsewhere" message every
time the user taps the volume or the connection comes back.

### Know what Home Assistant's state cannot tell you

An entity's state says what is true now, not how it got there. It cannot tell next from previous or a jump back in
the queue; it cannot tell "the sensor is off" from "the sensor is unreachable" unless you read `unavailable` and
`unknown` as their own values; a track change can pass through a brief `unavailable` or a report without a title; a
position is a sample with a timestamp that you extrapolate while playing. URLs in attributes can carry a token that
renews every few minutes, so compare them with the token removed. Design around these limits instead of guessing.

**Why:** guesses built on state history fail in the cases that matter. A guess at "skip back" from the tracks played
before reads a jump far back as "next".

**Mistake it prevents:** a screen that turns off because a sensor became `unavailable`, a cover downloaded again every
five minutes because its URL's token changed, or a "previous" indicator that is wrong half the time.

### Bound every HTTP request in time and size, and keep one TLS connection for a run of requests

Give every request a connect, write and read timeout, a total time limit for a streamed body, and a size cap for each
kind of reply; stream large bodies (images, XML) into their consumer in chunks rather than holding them whole. A TLS
handshake costs seconds and tens of kilobytes, so keep one connection open while a series of requests to the same
server follows, and choose polling intervals knowing each poll may be a handshake. Respect the server's answers: on
429 wait its `Retry-After`; on 401 stop until the credentials change, since servers block an address after repeated
failed logins; back off on 5xx and transport failures.

**Why:** an unbounded request can hang a worker or exhaust memory. A handshake per request makes a sync of many
requests take tens of seconds, and a short poll interval opens hundreds of TLS connections a day.

**Mistake it prevents:** a sync that takes a minute because each of its requests opened a new TLS session, or a board
locked out by its server because it retried a wrong token every few seconds.

### Price Bluetooth before you plan on it

The ESP32-S3 has Bluetooth Low Energy only, no Classic: no audio to speakers or headphones. The BLE controller needs
roughly 25–30 KB of internal RAM for as long as it is enabled, even with the NimBLE host's memory in PSRAM, and Wi-Fi
and BLE share one radio by time-slicing. Before promising a Bluetooth feature, measure the lowest free internal RAM
with it on against your floor. If it does not fit, run it in a separate mode entered by a restart, with the features
it does not need left off, and release the controller's memory (`esp_bt_mem_release`) in normal starts.

**Why:** internal RAM is the memory a touchscreen board runs out of first. A permanent 25–30 KB can take the lowest
free under the floor where Wi-Fi and the panel start to fail.

**Mistake it prevents:** designing a phone-remote or touchpad feature, then finding it cannot run beside Wi-Fi, TLS
and the display in the memory that is left.

### Show the connection's state as a look, keep the last content, and never go dark for it

Model the link as a small set of states (off, joining, connected, unreachable) and show "unreachable" only after a few
failed attempts, while retries go on. Show offline as a change of look on the current page (a mark, a muted state),
keeping the last content readable and the page usable, not as an error screen. Keep lists the user picks from stored,
so a picker shows its last rows at once and updates them when the server answers. Show the signal strength and
address in a status view, with levels (strong, fair, weak) rather than raw numbers alone. Never turn the screen off
or clear content because a connection dropped.

**Why:** short drops are normal on a home network. An error screen for each one makes a board that is mostly fine look
broken, and a blank picker while offline blocks settings that do not need the network.

**Mistake it prevents:** a red error screen at every router restart, or a settings picker that is empty until the
server answers.
