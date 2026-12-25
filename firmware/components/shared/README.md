# shared

Errors (`Result<T>`), main loop, NVS store, HTTP client, JSON, backoff, store guard.

Copied from esp32-commute-simple (Task 2, firmware base). Host tests: `tests/host/shared/`.

`HttpClient` sends GET, POST or PUT with an optional JSON body and bearer token; every status's body comes back.
The device adapter runs one worker task (12 KB of internal RAM), made with the client. The token is a secret: the client never logs it, a header or a body, and the ESP-IDF tags that would at debug level
(`shared/model/secret_log_tags.h`) are held at INFO by the client and dropped above INFO by the log ring. The device adapter's POST, headers and error
bodies are not host-tested: pairing the board proves them.

`port/ws_client.h` is the WebSocket port (bearer token, close code, refused upgrade); the device adapter is
`adapter/esp_ws_client.h` (`EspWsClient`: ping 30 s, pong and network timeouts 10 s, no auto-reconnect, redirects not
followed, messages joined by `model/frame_assembler.h` up to 256 KB). `adapter/psram_memory.h` is the PSRAM
`std::pmr` resource, `adapter/heap_room.h` the trial-allocation room check, `adapter/secret_log_levels.h` holds the
secret log tags at INFO or below, `model/step_timeout.h` splits a request's deadline into step timeouts.
