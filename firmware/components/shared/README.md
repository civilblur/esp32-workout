# shared

Errors (`Result<T>`), main loop, NVS store, HTTP client, JSON, backoff, store guard.

Copied from esp32-commute-simple (Task 2, firmware base). Host tests: `tests/host/shared/`.

`HttpClient` sends GET, POST or PUT with an optional JSON body and bearer token; every status's body comes back.
The token is a secret: the client never logs it, a header or a body. The device adapter's POST, headers and error
bodies are not host-tested: pairing the board proves them.
