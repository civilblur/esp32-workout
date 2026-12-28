# local_time

SNTP, `ClockService` and the Stockholm time rule. Needs `calendar` for the date type.

The clock's sources, highest first: the workout server's time, SNTP, Home Assistant's `Date` header (`ClockService`; the
spec's "Server time"). SNTP answers never set the clock by themselves: the adapter hands them to `ClockService`.

Copied from esp32-commute-simple (Task 2, firmware base). Host tests: `tests/host/local_time/`.
