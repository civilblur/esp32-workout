# Security

How to handle the secrets a networked touchscreen holds (Wi-Fi passwords, server tokens, a lock pattern) so that a
borrowed, lost or given-away board, or a flash dump made with free tools, gives away as little as possible, without
burning anything into the chip that cannot be undone. These rules cover logs, how long a secret lives in memory,
eFuses, the threat model, sealing secrets with a key, a lock screen and its limits, serial commands, where credentials
may be sent, every copy a secret can leave behind, credentials that can be revoked, and outside data (images, replies,
text) that must never run as code or overflow a buffer. Secrets in files and what NVS
leaves after an erase are in [storage.md](storage.md), with backups that leave secrets out.

## Rules

### Never log a secret; log that something happened

Never write a password, token, key, pattern or anything derived from them to a log, at any level. Log the event
instead: "login set", "unlocked", "wrong pattern (3 in a row)". Log request paths without their query string, log
"sending access token" without the token, and keep the maximum log level at info so library debug dumps of headers
are compiled out. Input that can draw a secret (touch points on a pattern screen) is logged without its coordinates.

**Why:** logs end up in many places: a serial capture, a log file kept by tools, a ring buffer readable on screen, a
pasted bug report. A secret in any of them is out for good.

**Mistake it prevents:** a token in a URL's query string printed by an HTTP log line, or a pattern reconstructed from
logged touch points of a drag across the lock grid.

### Hold a password only until it is sent, and store a token instead

Use a typed password once, for the login request, and drop it. Store the token the server gives back, never the
password. Where a service offers app tokens or app passwords, ask for one of those instead of the account password,
and say so next to the field.

**Why:** a stored password can be read from a flash dump and reused everywhere the person uses it. A token is limited
to one service and can be revoked there.

**Mistake it prevents:** a board that keeps the user's account password in flash for months because it was convenient
for re-logging in.

### Wipe secrets from memory after use, and keep keys out of memory that survives a restart

Overwrite buffers that held a secret as soon as they are done (a serial line, a typed token, a pattern's text, copies
of a derived key) with a wipe the compiler cannot remove (`mbedtls_platform_zeroize`). Keep a key in one fixed buffer,
never in long-lived stack objects, which a core dump captures. Never keep a key in RTC memory or anywhere else that
survives a soft restart. Accept, and write down, that a board taken while powered and unlocked holds its secrets in
RAM anyway: unplug to lock.

**Why:** RAM and PSRAM both survive a soft restart. Someone who can flash their own firmware without cutting power
could read what was left. A core dump saves live task stacks.

**Mistake it prevents:** a key kept in RTC memory "so the user need not unlock after a restart" read by a firmware
flashed without a power cut, or a token left in a buffer that ends up in a crash dump.

### Never burn an eFuse without a decision for that step, and make the build refuse configs that do

eFuses are one-time bits. Treat every option that burns one as a separate, explicit decision by the device's owner, and
make the build fail (`#error`) on any such option in `sdkconfig`, so it cannot arrive by a copied config. Know which
ones they are: NVS encryption with the HMAC scheme burns a key block by itself on the first boot; flash encryption burns
its key and boot counter (and on the S3 also encrypts PSRAM traffic, a risk for an RGB panel's bandwidth); Secure Boot
burns key digests, can turn off JTAG and switch download mode to secure mode, and a lost signing key means that board
never takes new firmware; some ROM download mode options burn too (the default does not). Reading eFuses (the MAC, a
summary) is fine.

**Why:** a burned eFuse cannot be unburned. A development board with Secure Boot or release-mode flash encryption can
stop accepting serial flashing for good.

**Mistake it prevents:** turning on "NVS encryption" as a quick win and finding a key burned on first boot, or a board
bricked for development by a security option copied from an example.

### Write down the threat model, and which risks you accept

Say in one place what the protection is for and what it is not for: for example, "a found, borrowed or given-away
board, or a free-tool flash dump, yields no readable Wi-Fi password or token", but not "a determined attacker with a
flash copy and time to guess offline". Rank the secrets: a Wi-Fi password is usually worse to lose than a server token,
because it is shared by every device, opens the whole network, is often reused, and cannot be revoked for one board.
List the leftover exposure you accept. Call a key compiled into the firmware or derived from the MAC what it is:
obfuscation, since anyone with the flash has both.

**Why:** without a written aim, every review argues from scratch, and protection effort goes to the wrong secret.
Without eFuses, nothing on the chip is secret from someone holding the board; only something the user supplies is.

**Mistake it prevents:** calling MAC-derived "encryption" secure, or protecting a revocable token carefully while the
Wi-Fi password sits in plain text.

### Seal secrets with a key derived from what the user enters

Without eFuses, real protection at rest needs a secret the board does not store: a pattern, PIN or passphrase entered
at each start. Derive the key with a slow, salted function (PBKDF2-HMAC-SHA512 with a random salt and an iteration
count measured on the board to take about a second), on a low-priority task with a "checking" message on screen.
Encrypt each value with an authenticated cipher (AES-256-GCM) whose associated data names the value's key and the
key's generation, so a sealed value cannot be moved to another key. Never reuse a nonce: a stored counter moved ahead
by a block at each unlock, before any nonce of that block is used, works. Seal only what is truly secret, keep names,
URLs and usernames plain beside it, write each new value and read it back before removing the old, and wipe old plain
copies from flash ([storage.md](storage.md)).

**Why:** a fast or unsalted key falls to a quick offline search. Nonce reuse in GCM leaks the authentication key and
the XOR of the plaintexts. Plain non-secret fields mean that forgetting the key costs only the secrets.

**Mistake it prevents:** a "locked" board whose secrets are still readable as old plain copies in a dump, or a
forgotten pattern that wipes every setting instead of only the passwords.

### Make a lock fail closed, count tries before checking, and never lock the owner out for good

With a lock set, a start with no key opens only the unlock screen: no network join, no setup, no menu, and the secret
store answers "locked" for any read, write or erase of a secret key (never "not found", which would let a service
write a fresh plain value over the sealed one). Store each try before checking it, so cutting the power during the
check gives no free try. After a few free tries, wait (doubling, capped), derived from the stored count and timed on
uptime, never from a stored clock time ([time.md](time.md)). Offer a "forgot" path at all times, also during a wait,
that erases only the secrets and the lock. State the lock's limits: a flash copy can be guessed offline with no wait,
and short or predictable shapes fall quickly.

**Why:** a lock that lets the app run before unlock ends up storing new plain secrets beside the sealed ones. A lock
that can brick itself (a wait read as decades after a power cut) costs more than it protects.

**Mistake it prevents:** joining a new network on a locked board and storing its password in plain text, or a lock
whose wait, stored as an end time, reads as 56 years after a power cut.

### Make serial commands no stronger than a finger, and refuse secret ones on a locked board

Serial commands for tools and tests are a second door. Read them raw from the UART driver (no console that echoes),
and never log a line that can carry a secret. An unlock over serial uses the same try count and wait as the screen,
and never draws the pattern it was sent on the screen. Serial touches go through the same input path as a finger, so
they can do nothing a finger cannot. Commands that set or send credentials, or change where they go, are refused while
the board is locked.

**Why:** whoever has USB access can already flash any firmware, so a serial door that is exactly as strong as the
screen gives nothing new. One that skips the wait, echoes input or works while locked does.

**Mistake it prevents:** a test tool that unlocks the board by drawing the pattern on screen at every restart for
anyone nearby to see, or a serial command that points a stored token at another server on a locked board.

### Send credentials only to the server they belong to

Attach a token only to requests whose scheme, host and port match the server it was issued for; other URLs from the
same server (images on another host, links in replies) go without it. Do not follow redirects on requests that carry
credentials, refuse a reply that points at another origin, and drop a stored token when the user changes the server's
origin, so it must be typed again.

**Why:** a server reply, a redirect or a changed setting can point anywhere. A token sent there is as good as the
password.

**Mistake it prevents:** a bearer token sent to a third-party artwork host, or a CalDAV token handed to another server
because a reply listed an href on it.

### Check every outgoing connection against the destinations the owner set

Give the firmware one check that every client calls before it connects (HTTP, WebSocket, a calendar server, a media
player, a time server): the host and port must be one the owner set in the settings, read from the settings at the
moment of the check, never a fixed list, so a changed address replaces the old one at once. Refuse anything else
before connecting, and log the refusal with the host and port only (never a path, a query or a token), once in a row
so a poll does not flood the log. Allow an address the owner is setting up while its key is read for trust. Say
plainly what it is: a guard against outside data (an href in a reply, an image URL, a redirect target) steering a
request elsewhere, not a firewall; code already running on the board can still connect, so the parsers stay hardened.

**Why:** a board follows URLs it is handed by servers. One check in one place is easy to review; a rule spread over
each client is forgotten in the next one.

**Mistake it prevents:** a media server's reply that names an image on an attacker's host, fetched by the board (and,
before the token rule, sent a token), or a new client added later that connects wherever its replies point.

### Pin a self-hosted server's key, and the address its name had when trusted

For a server the owner runs (often with a self-signed or private certificate), trust its key, not a CA: connect once,
read the certificate's public key, show its SHA-256's first characters and ask the owner to trust it, then accept only
that key (an mbedTLS verify callback that clears the flags only for the pinned key and fails the handshake for any
other; a placeholder trust anchor so verification runs at all; a connection whose key was never compared is never
used). For a server named by DNS, also store the IPv4 address the name had then and connect to that address, keeping
the name for SNI and the Host header, so a spoofed DNS answer can't move it; if the server really moves, fail with a
clear log line and let the owner trust it again by saving the address. Let a tool compute the same pin on the
computer (`openssl s_client -servername` → `x509 -pubkey` → `pkey -pubin -outform der` → SHA-256). Prove the check
with a real handshake in a host test.

**Why:** a CA bundle trusts hundreds of authorities for a server the owner already knows, and DNS on a home network is
easy to answer falsely. A pin and an address make the trust exactly one key at one place.

**Mistake it prevents:** a calendar token sent to whoever answered DNS for the server's name with any valid
certificate for it, or a "trusted" connection that skipped the comparison because the handshake took another path.

### Find every copy of a secret, including the ones your tools make

A secret has more copies than the one you store: the Wi-Fi driver's own NVS copy (set its storage to RAM and keep
credentials yourself; firmware flashed before yours may have left some), old NVS entries after an erase, backups, crash
dumps, and on the development side, command lines, tool logs and job files. Keep test secrets in one git-ignored file
(`chmod 600`) that tools read themselves, so they never appear in argv, a log or a queue's files; commit the ignore rule
before anyone works in a fresh checkout. Erase the settings partition before giving a board away.

**Why:** protecting the stored copy is wasted if the same secret sits in plain text one layer down, or in a shell
history on the development machine.

**Mistake it prevents:** a sealed Wi-Fi password still readable in the driver's `nvs.net80211` namespace, or a test
pattern committed by a worker whose checkout did not yet ignore the secrets file.

### Prefer credentials that are narrow and can be revoked

Since nothing on the board stays secret from someone holding it, limit what a stolen secret opens. Use a dedicated,
non-admin server user for the devices, limited to the local network, so deleting it kills every token it had. Put the
devices on their own Wi-Fi network with its own password (per-device passwords or WPA3 where the router offers them).
On log out, revoke the token on the server, not only on the board, and log in with a per-device client id so the
server's token list names each board.

**Why:** revocation works after the fact, when the board is already gone. A token for a local-only user is useless off
the network.

**Mistake it prevents:** a lost board whose token keeps full admin access for months, because "log out" only deleted
it locally and it belonged to the owner's main account.

### Treat every byte from outside as hostile: check sizes on the header, before anything is allocated

An image from a server, a reply, a file on a card: whatever a parser reads may have been made to break it. Decode only
the formats you expect, by their magic bytes (JPEG `FF D8 FF`, PNG's 8-byte signature), and refuse everything else as
unsupported. Read the size from the header and refuse it against a hard limit (each side 1 to a few thousand pixels)
before asking for any memory; then take the memory from a budget (free PSRAM less a reserve), never from what the file
says. Cap every download and every reply. Do sizes in a width that can't overflow on the 32-bit chip (`size_t` is 32
bits there: a 65535 × 65535 image's byte count wraps), and keep values a file controls (a shift, a quantizer, a running
sum) clamped or in 64 bits. Fuzz each such parser on the computer with sanitizers ([testing.md](testing.md)).

**Why:** a parser is the one piece of code an outside party can drive at will. A size that wraps, a count that runs a
loop past its buffer, or a signed overflow the compiler optimizes on is how a picture turns into a crash or worse.

**Mistake it prevents:** a header claiming 65535 × 65535 that makes the decoder multiply past 32 bits and allocate a
tiny buffer for a huge image, or a broken progressive JPEG whose DC terms overflow `int` (undefined behaviour).

### Keep outside text as text: never a format string, never markup

A title, an artist, a task name or an alert text from a server is data. Pass it as an argument (`"%s"`, or the
logger's own `%.*s`), never as the format of `printf`, `snprintf`, `ESP_LOGx` or `lv_label_set_text_fmt`; build the
code you can on the computer with `-Wformat=2 -Werror` so a non-literal format fails the build. Leave the UI library's
inline markup off for labels that show outside text (LVGL's label recolor, `#rrggbb text#`, is off by default: never
turn it on for them).

**Why:** a `%n` or a run of `%s` in a song title reads or writes memory through a format string; markup lets a server
restyle or hide parts of the screen.

**Mistake it prevents:** `ESP_LOGI(TAG, title)` that works for months until a track called "100%s" crashes the board.

### Turn on the chip's cheap protections against memory bugs

Enable what costs little and turns a memory bug into a clean reboot instead of code running on: stack smashing
protection (`CONFIG_COMPILER_STACK_CHECK_MODE_NORM`: a canary in each function with a local array, a few percent of
flash), the ESP32-S3's memory protection (`CONFIG_ESP_SYSTEM_MEMPROT_FEATURE` with its lock: data memory can't be run,
code memory can't be written), and FreeRTOS's stack-overflow check (the canary method). None of these burns an eFuse.

**Why:** fuzzing finds most parser bugs, not all, and libraries you can't fuzz (ROM decoders, vendor code) read outside
data too. These make the remaining bugs crash instead of being exploitable.

**Mistake it prevents:** a stack buffer overflow in a decoder that overwrites a return address and runs on silently.
