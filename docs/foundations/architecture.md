# Architecture

How to lay out the firmware's code so that most of it can be tested on a computer, threads never fight over state,
and an agent or a new reader can tell what a thing is from its name. The rules cover feature slices and the
dependencies between them, the layers inside a slice, the purity rule that keeps rules free of hardware, one thread for
state and worker tasks for blocking work, one error type, a naming grammar and glossary checked by a script, docs that
change with the code, and pure models for the rules people keep getting wrong. Which core each task belongs on is in
[rendering.md](rendering.md) ("Keep core 0 for the panel's refill"); the storage worker is in
[storage.md](storage.md); host tests and the simulator themselves are in [testing.md](testing.md).

## Rules

### Organise the code by feature, one component per feature

Give each feature (Wi-Fi, the server connection, the player, an app, the screen schedule) its own ESP-IDF component
under `components/`, holding everything that feature needs: its rules, its storage, its network calls and its screens.
Add a few shared components underneath: one for errors, the main loop and the storage worker, one for the board's
hardware, one for the UI kit. The application's `main/` only builds the services, wires their callbacks together and
runs the start-up sequence; it holds no feature rules of its own. Add a slice by writing its terms into the glossary,
then its model and service with host tests, then its adapters and screens.

**Why:** a change to one feature then touches one folder, and a reader finds a feature by its name. A component per
feature also gives each one its own dependency list, which the next rule uses.

**Mistake it prevents:** a `main` that grows into thousands of lines of every feature's rules, where a fix to one
screen breaks another and nothing can be tested without the whole app.

### Let the build enforce the dependency graph, and draw it

Draw the graph of which slice may use which, with arrows pointing only downwards, and make each component's `REQUIRES`
list match it: that list is then the only way one slice can reach another, and a forbidden include fails the build.
Keep slices at the same level ignorant of each other; when one must react to another (start the server connection once
Wi-Fi joins), `main` connects them through callbacks. Keep the UI kit free of every feature slice: generic types it
needs (a link state, a status line, a menu entry) live in the UI kit, and features fill them in. Note every exception
to the graph next to it.

**Why:** a graph that only exists in someone's head erodes one convenient include at a time. With the build checking
it, a cycle or an upward dependency is a compile error on the day it is written, not a tangle found months later.

**Mistake it prevents:** two features that include each other, so neither can be built, tested or removed alone.

### Split each slice into model, port, service, adapter and ui

Inside a slice, give each kind of code its own folder. `model/` holds types, rules and wire formats (parse a reply,
build a request, decide what a screen shows). `port/` holds abstract interfaces to the outside world (a key-value
store, an HTTP client, a clock, a scheduler). `service/` is the slice's public face: it owns the model's state, calls
ports and reports changes through `on_*` callbacks. `adapter/` implements ports with ESP-IDF (Wi-Fi, HTTP, NVS, the
JPEG decoder). `ui/` holds the screens. A slice has only the layers it needs; a board component may be adapters only.

**Why:** the layer a file sits in says what it may do. The model and the service hold every decision, so they are what
needs testing; adapters are thin enough to check on the device.

**Mistake it prevents:** a rule buried in an HTTP callback or a button handler, where it can only be tested by flashing
the board and tapping.

### Keep models, ports and services pure, and check it with a script

Files in `model/`, `port/` and `service/` include only the C++ standard library, portable libraries such as a JSON
parser, and other slices' pure headers. No ESP-IDF, FreeRTOS, the UI library, NVS or `sdkconfig`. Time comes from a
clock port, delays from a scheduler port, storage from a store port. Write a small script that fails when a pure folder
includes a forbidden header, and run it in the smoke check. When a pure model needs a value that lives in an impure
layer (a touch distance from the UI kit's tokens), the caller passes it in.

**Why:** pure code compiles on the computer, so every rule and every service runs in host tests in seconds, with
fakes in place of the network, the flash and the clock. The same code also runs in a desktop simulator. Without a
check, one convenient `esp_timer_get_time()` in a service ends both.

**Mistake it prevents:** a service that can no longer be built on the host because of one hardware include, after
which its tests are quietly dropped.

### Put every integration behind a port shaped by the feature, not by the provider

A feature that talks to the outside (what is playing, a task list, events that raise an alert) defines its own port
in its own terms: the data it shows, the commands it sends, and anything to fetch as a plain request such as a URL
with headers. Each provider is an adapter that maps its own data to that port and keeps its own login and protocol
inside. The feature, its screens and its settings never name a provider. Alerts work the same way: sources publish
events in one shape, and a condition (a track's hundredth play, a chosen artist playing, a sensor crossing a value)
is a small rule over those events, whichever source sent them.

**Why:** a second provider then costs one adapter and its settings. Tests feed the port with a fake, and the
simulator can show every state without any service running.

**Mistake it prevents:** a feature built around its first provider's data model, which turns the second provider
into a rewrite of the feature rather than an addition.

How to set this up from the first commit (features and providers, a checker, a fake provider, events and
conditions): [integrations.md](integrations.md).

### Make screens views, and keep the UI layer free of ESP-IDF too

A screen takes a view struct (what to show) and a set of callbacks (what the user did), and knows nothing about
services. `main` maps services to views and callbacks to service calls. Then extend the purity rule one step: `ui/`
files and `main`'s wiring may include the UI library but not ESP-IDF, FreeRTOS or NVS, so they build in a desktop
simulator that uses the same UI library version. Only the real `app_main` and the adapters are device-only. The
simulator then runs the real screens, fed from scenario data, and the real app with fake adapters.

**Why:** most UI work is layout and states. Designing a screen in a desktop window, with a screenshot of every state,
is far faster than a flash per change, and the screenshots are what a reviewer signs off.

**Mistake it prevents:** a screen that reads a service directly and so can only be seen on the board, in the one
state the board happens to be in.

### Run all state on one main loop; everything else posts jobs

Give the app one main-loop task that runs every service, model and screen. Every other task (Wi-Fi events, HTTP
workers, the WebSocket client, the storage worker, touch sampling) and every UI library callback never touches state:
it calls `post_job(...)` with a closure, and the main loop runs the jobs in order. Timers post too, through a scheduler
port. Run each job under the UI library's lock, so a job may update screens directly. This includes callbacks the UI
library fires on its own task, such as its timers: they post a job rather than read a service.

**Why:** with one thread owning state there are no data races, no mutexes in the rules and no ordering surprises, and
the same code runs single-threaded in host tests and the simulator.

**Mistake it prevents:** a UI library timer or a network callback reading a service from its own task while the main
loop changes it, which fails rarely and only on the device.

### Make a posted job check that what it updates still exists

A job runs some time after it was posted. By then the screen it meant to refresh may have closed, the request it
answers may have been replaced, or the user may have logged out. Capture an identity (the screen object, a request
number, a generation count) when posting, and have the job return at once when it no longer matches the current one.

**Why:** posting moves work in time. Everything a job captured was true when it was posted, not when it runs.

**Mistake it prevents:** a refresh that writes into a deleted screen and crashes, or a late reply that overwrites newer
data on screen.

### Put blocking work on worker tasks, ranked below the main loop

Anything that can block (an HTTP request, a TLS handshake, a file read, an image decode, a key derivation) runs on a
worker task, never in a main-loop job, because every job holds the UI lock and a blocked job freezes the screen and
touch. Give each kind of resource its own worker with a queue, so requests to one server go in order and one slow
request holds up only its own queue: a slow download on the REST worker must not delay the WebSocket. Rank workers
below the main loop, and slow, low-value work (key derivation, a flash scrub) below those. Log any job that holds the
lock for longer than a set limit, and log the longest job seen, so a slow job is found before the watchdog finds it.

**Why:** the main loop must stay free to run animation steps and taps. Priorities decide who waits when the CPU is
busy, and the answer should always be the worker, not the screen.

**Mistake it prevents:** a screen that freezes for seconds while a request times out, or a whole sync stalled behind
one large file because everything shared one worker.

### Use one error type: a Result, never exceptions

Turn C++ exceptions off and return `Result<T>` (`std::expected<T, Error>`) from everything that can fail. Make `Error`
an enum that names the cause (`network_unreachable`, `tls_rejected`, `auth_rejected`, `too_large`), not a string.
Turn an error into words only at the edge, in a screen or one function that makes a message, using the copy table's
exact text. Since `std::vector` and `std::string` abort when they cannot grow with exceptions off, check room before
any allocation sized by outside data (see [memory.md](memory.md)).

**Why:** one mechanism means every caller handles failure the same way and a reviewer can see each unhandled
`Result`. A cause, unlike a message, can be tested and mapped to the right copy.

**Mistake it prevents:** a mix of error codes, booleans, null pointers and log-and-continue, where some failures are
silently lost and others crash.

### Name things by a grammar, and let a checker enforce it

Write a short naming guide and check it with a script in the smoke check. Functions start with a verb from a closed
list, each verb with one meaning that says whether the call can fail and whether it does I/O: `get` reads memory and
cannot fail, `read` reads storage and can, `fetch` is a network request, `parse` and `encode` cross a wire format,
`make` builds a value, `apply` folds an event into state, `post` queues a job, `open` and `close` show or remove a
screen. Callbacks are `on_<subject>_<past verb>`. Quantities carry their unit (`_ms`, `_px`, `_pct`, `_bytes`).
Ban vague words (`handle`, `process`, `data`, `info`, `Manager`, `Helper`). Adding a verb means adding a row to the
guide with a meaning no other verb has, and adding it to the checker.

**Why:** a reader, or an agent, can tell from `fetch_time_zone` that it goes over the network and can fail, and from
`get_backoff_delay_ms` that it cannot, without opening either. A checked grammar stays consistent across hundreds of
files and many authors.

**Mistake it prevents:** `handle_data`, `processInfo` and `doUpdate` side by side, and time spent reading code to find
out what each one touches.

### Keep a glossary, and add a term before using it in code

Keep one glossary: each term with one meaning, its code name and, where it differs, the word the screen shows. Add a
term there before using it in code or docs, and use the same word everywhere afterwards. Record the words the owner of
the device prefers for things they talk about, and use those in the docs too.

**Why:** two words for one thing, or one word for two, is how a request gets built as the wrong feature. A glossary
also lets an agent new to the code use the project's words from its first change.

**Mistake it prevents:** "layout", "page" and "screen" used for the same thing in three files, and a change made to
the wrong one.

### Change the docs in the same commit as the code

Keep one document per feature with its rules and exact values (timeouts, limits, mappings), its public interface, its
stored keys and its copy, from a fixed template. A behaviour change updates that document in the same commit; a new term
updates the glossary; a new verb updates the naming guide and the checker. Keep a log of the owner's decisions and the
reasons, so a later change does not undo a deliberate choice (see [working-with-agents.md](working-with-agents.md)).

**Why:** the docs are what the next person, or the next agent, reads before touching the code. Docs that lag the code
send them the wrong way with full confidence.

**Mistake it prevents:** a spec that describes last month's behaviour, and a "fix" that brings back what the owner
asked to remove.

### Put fiddly interaction rules in a pure model, and test every sequence

When a screen's behaviour depends on the order of taps (a date and time picker with shortcuts, a grace period that
restarts, a gesture recogniser), write its rules as a small pure class: state in, an `apply_*` per user action, a
`make_rows()` or similar for what to show. Fix anything time-dependent (today, "two hours from now") when the screen
opens and pass it in. Test it two ways: a table of named cases agreed with the owner, and a brute-force walk over every
sequence of actions up to a few steps long from each starting state, checking the rules hold after every step.

**Why:** rules spread through screen code are fixed one reported sequence at a time, and each fix breaks a sequence
nobody tried. An exhaustive walk over a pure model tries thousands of sequences in milliseconds, including the ones a
person would never think to tap.

**Mistake it prevents:** a run of "fixed X, broke Y" changes to one picker, each found by the owner on the board.

This project's own map (every doc and component) is in [ARCHITECTURE.md](../../ARCHITECTURE.md) at the repo root.
