# app

The thin app core: `model/start_plan` (crash count, safe start, `should_start_wifi`), `model/page_stack`,
`model/record_time_source` (`AppPorts::record_time`),
`src/ui/`'s controllers (setup, HOME, ROUTINES and its routine and exercise editors, the session screen, SETTINGS),
`model/serial_command` (tap, drag, tap-text, type, wifi-join, memory, log-dump; erase-user-data and crash in test
builds), `serial_dispatch`, `find_label`, the safe start screen. `app::start_app` is declared in `app.h`. Never requires `board` (board requires app): what it needs from the board comes in as function objects.
