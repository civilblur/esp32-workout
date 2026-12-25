# app

The thin app core: `model/start_plan` (crash count, safe start, `should_start_wifi`), `model/page_stack`,
`model/record_time_source` (`AppPorts::record_time`), `model/boot_sequence` (the boot screen's order, timeouts and the
training coefficient), `ui/boot_view_copy` (its words),
`src/ui/`'s controllers (the boot screen with the Wi-Fi join, setup, HOME, ROUTINES and its routine and exercise editors, STATS, MUSIC, the session screen, SETTINGS with its equipment, Wi-Fi and Server pages),
`model/serial_command` (tap, drag, tap-text, type, wifi-join, memory, log-dump; erase-user-data and crash in test
builds), `serial_dispatch`, `find_label`. The safe start is the boot screen's safe state. `app::start_app` is declared in `app.h`. The app also starts sync (`AppPorts::sync`; never in a safe start), passes it the link and shows its status word. Never requires `board` (board requires app): what it needs from the board comes in as function objects.
