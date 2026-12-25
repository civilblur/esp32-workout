# demo

Fake providers for the simulator and tests: demo Wi-Fi radio, demo system time, memory KV store, memory journal files, and a made-up
training history (`demo_training.h`: the Home mockup's 16 weeks, a running session) and a made-up music player
(`demo_media_source.h`).

`demo_sync_server.h`: the server `workoutd` in memory, behind `shared::HttpClient` (protocol/README.md): pairing,
push, pull and the faults a test or the simulator asks for. It cannot answer a page too large for the client or an
`unsupported` journal write, so those two branches of `SyncService` run in no test.

Copied from esp32-commute-simple (Task 2, firmware base). Host tests: `tests/host/demo/`.
