# Integrations

How to connect a firmware's features to outside services (media players, task lists, home automation, music
servers) so that each service is a plug-in rather than part of the feature. The aim: adding a provider is writing one
mapping, and no feature, screen or setting ever names a provider. Set this up before the first provider is written;
retrofitting it later means untangling a feature from the provider it grew around.

## Rules

### Split components into features and providers from the first commit

A feature component owns what the user sees and does: now playing, a task list, alerts. A provider component owns
one outside service: its protocol, its login, its data model. Providers depend on features (they implement the
features' ports); features never depend on providers. Only the start-up code (`main`) knows both and connects them.

**Why:** the direction of the dependency decides which side is replaceable. When the feature depends on the
provider, every provider type leaks into the feature's code, tests and settings.

**Mistake it prevents:** a player whose service takes a Home Assistant connection and stores Home Assistant entity
ids, so a second media source would have to be threaded through the whole feature.

### Let a checker fail when a feature depends on a provider

List which components are features and which are providers, and check it in the smoke check: a feature's build file
may not require a provider, and a feature's source may not include a provider's headers. Run it from the first
commit, when it has nothing to complain about.

**Why:** the shortcut is always one include away, and it looks harmless at the time. A rule in a document is read
once; a failing check is read every time.

**Mistake it prevents:** a provider type used in a feature "just this once", which becomes the feature's data model
within a few changes.

See [architecture.md](architecture.md) for enforcing the rest of the dependency graph.

### Write the port before the first provider, in the feature's own terms

For each feature, write its port first:

- **Data:** the state the feature shows, in its own types (a now-playing record with title, artist, state,
  position, duration; a task with title, due date, done).
- **Commands:** what the user can ask for (play/pause, next, previous, set volume; add, edit, complete a task).
- **Capabilities:** which commands this provider supports, so the screen hides a button rather than sending a command
  nobody handles.
- **Media:** anything to fetch (a cover image) as a plain request, such as a URL with headers, built by the provider.
- **Identity:** opaque ids for items (a track, a queue position, a task) that the feature compares but never parses.

**Why:** a port written before any provider describes what the feature needs. A port written after one describes
that provider.

**Mistake it prevents:** fields named after one service's API (`entity_picture`, `media_position_updated_at`) ending
up in the feature's model.

### Give each port a written schema: fields, units, unknowns and a version

Describe every port's data and events as a schema, kept next to the port's types: each field's name, type and unit
(seconds or milliseconds, 0–1 or 0–100, UTC or local), whether it is required, what "unknown" looks like (a missing
value, never a magic 0 or empty string that means two things), the allowed values of every enumeration, and a
version number. The C++ types are the source of truth; the schema is the table a provider author reads, and a test
checks the two agree (a field added to the type and missing from the table fails).

**Why:** without a schema each provider guesses. One reports a position in milliseconds, another a duration of 0 for
"unknown", a third an empty title for "nothing playing", and the feature fills up with special cases per provider.
A version lets stored or exchanged data (events, caches, backups) say which shape it is in.

**Mistake it prevents:** a progress bar that jumps because one provider's position is in a different unit, or a
"0 s" duration treated as a real length.

### Let simple providers be a declarative mapping, not code

Many providers are a JSON document fetched or pushed over HTTP or a WebSocket. For those, write one generic adapter
that reads a mapping table: for each schema field, where it is in the provider's document (a path such as
`state.attributes.media_title`), how to convert it (a unit, an enumeration table, a date format), and which request
each command becomes. A new simple provider is then a new table, checked against the schema, with no new firmware
code. Keep hand-written adapters for providers that need a login flow, a binary protocol or real logic.

**Why:** most of a provider adapter is the same plumbing (fetch, parse, pick fields, convert). Writing it once means
each provider costs only its differences, and a mapping table is easy to test and review.

**Mistake it prevents:** five near-identical adapters, each with its own parsing bugs, for services that differ only
in their field names.

### Validate provider data at the edge, against the schema

The adapter checks what the provider sent before the feature sees it: required fields present, numbers in range,
enumerations known, strings within their length limits, sizes capped (see [memory.md](memory.md)). Data that fails
becomes "unknown" or an error the feature knows how to show, never a half-filled record.

**Why:** the feature can then trust every value it gets. Outside data is wrong sometimes (a missing field after an
update, a negative position, a title of several kilobytes), and the port is the one place to catch it.

**Mistake it prevents:** a crash or a garbled screen deep in the feature, caused by a provider sending something its
mapping never expected.

### Keep each provider's mapping, login and quirks inside its adapter

The adapter turns the provider's data into the port's types and the port's commands into the provider's calls. Its
login (tokens, sessions), its discovery, its retry rules and its oddities (a state that says "buffering", a position
reported with a timestamp, a queue that only some players expose) stay inside it. Test each mapping as a pure
function: provider data in, port data out.

**Why:** the mapping is the only part that changes per provider. Kept pure and in one place, it is small, fully
tested, and the whole cost of a new provider.

**Mistake it prevents:** provider rules scattered across the feature's service and screens, found one bug at a time
when the second provider behaves differently.

### Give data that several features share one owner

When features share data a provider identifies (this project's stops and lines: a stop's stop area, its mode, its
lines, its second-source id), one service owns it: it reads it from the port (the adapters map each provider's data
first), resolves what is missing, and is the only code that writes it back. Features read from it and never patch the
shared data themselves.

**Why:** two writers of one record race and disagree; one owner decides once, in one place, and logs it.

**Mistake it prevents:** a stop narrowed by name in setup, looked up again by site in a refresh and written back by a
third service, each a little differently (owner 2026-12-08: the metro chosen, the railway station of the same name
used; this project's `app::StopDirectory`).

### Ship a second provider from day one: a fake one

Give every port a demo or fake provider from the start, used by the desktop simulator, by the host tests and by a
demo mode on the device. It must go through exactly the same port as the real provider.

**Why:** a port with one implementation is never tested as a port. The fake proves the feature works without the
real service, and it lets the simulator show every state (nothing playing, a long title, an error) on demand.

**Mistake it prevents:** a "generic" port that quietly assumes the only provider's behaviour, discovered when the
second real provider arrives.

### Give events one shape, and make an alert a condition over events

Sources publish what happened as events in one shape (a source, a kind, a subject, values, a time): a track started,
a play count changed, a sensor crossed a value, a task fell due. An alert is a condition over those events (kind is
"track started" and artist is X; play count reached 100) plus what to show. New alert ideas are new conditions, not
new code paths in the alert screen.

**Why:** alerts are where integrations meet: any source can be the reason for one. With one event shape, a condition
works whichever provider sent the event, and a new provider's events are usable by every existing condition.

**Mistake it prevents:** an alert feature that only understands one service's notifications, so each new source
needs its own alert plumbing.

### Keep provider settings with the provider, feature settings neutral

A provider's settings (server address, login, which player or list to use) belong to its adapter and its own settings
screen. The feature's settings (what a page shows, how alerts look) never name a provider. Choosing the active
provider for a feature is one setting of the feature, listing the providers that are configured.

**Why:** settings are part of the feature's interface. A feature setting that holds a provider's id (an entity id, a
server path) ties the feature to that provider as firmly as code does.

**Mistake it prevents:** a settings menu where switching services means re-entering half the feature's options, and
settings keys that no longer make sense once a second provider exists.

### Decide what happens with two providers before building the second

Write down how the active provider is chosen (one at a time, a priority, or several shown together), what happens
when the active one goes offline, and whether another may take over. Make it a feature rule with tests, not a
provider detail.

**Why:** two providers raise questions one provider never did (both report something playing; one is offline). The
answer belongs to the feature, so it is the same for every pair of providers.

**Mistake it prevents:** behaviour that depends on which adapter happened to report last.
