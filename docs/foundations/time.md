# Time

How a board with no clock battery gets the time, turns it into local time, and uses it in schedules, forms and
timed events. The ESP32-S3 starts every boot at 1970 and only learns the time from the network, sometimes minutes
later, sometimes not at all; its C library has no time zone database, only POSIX TZ strings. These rules cover time
sources, what to show and do before the time is known, time zones, schedules across midnight, "today" in forms,
relative shortcuts, dates without a time, timed events, and the sun's times worked out on the device. How a schedule
drives the backlight is in [backlight-and-power.md](backlight-and-power.md).

## Rules

### Measure waits on uptime, and act on the clock only once it is known

Keep two kinds of time apart. Durations (a lock-out wait, a retry, a timeout, a wake window) count on the monotonic
uptime clock, from values that survive a restart only when they must (a count, never a wall-clock moment). Wall-clock
time is used only once it is known (synced, or set by hand). Until then, every rule that needs it waits and says so on
screen: a schedule does not switch the screen off, an alert does not fire, a count of tasks due today shows nothing
rather than counting against 1970.

**Why:** after a power cut the clock reads 1970, and it can jump by decades, or by a few seconds, at any sync. A wait
stored as a wall-clock end time is wrong after either.

**Mistake it prevents:** a lock-out that never ends (or ends at once) because its end time was stored in 1970, or a
sleep schedule that turns the screen off at the wrong hour because it ran before the first sync.

### Show a clock that is clearly not set yet, and keep the last date

Before the time is known, show something that reads as "not set" rather than a plausible wrong time: for example
00:00 counting from boot, with the date hidden. Store the last known local date (written at most once a day, when it
changes), so a manual time entry after a restart only needs the time, and a clock face can show the right day while it
waits. Never treat this stored date as a known time.

**Why:** a confident wrong time (1970, or a stale time from before the restart) is believed. A stored date is cheap to
keep and makes the board useful sooner, as long as nothing schedules on it.

**Mistake it prevents:** a clock showing 01:00 on 1 January 1970, or a board that writes the date to flash every
second.

### Keep your own list of time sources, in order, with a fallback

Give the board more than one time source and keep the order yourself: try one at a time from the first, move on when
it gives no answer within a set time, and return to the first one later. lwIP's SNTP client, given several servers,
stays with whichever one answered and never goes back. A server you already talk to can be a source too: an HTTP
`Date` header gives UTC to the second; add half the round trip and half a second, and set the system clock only when
it is not set yet or off by more than a couple of seconds, so two sources never make it jump back and forth.

**Why:** one NTP server is a single point of failure: a network that blocks it never syncs. And a clock nudged by
every reply wobbles visibly on a seconds display.

**Mistake it prevents:** a board on a network that blocks `pool.ntp.org` that never learns the time, or a clock that
steps back and forth by a second as two sources take turns.

### Compile a time zone table into the firmware, and say when the zone is unknown

Servers and users name time zones by IANA name (`Europe/Stockholm`); ESP-IDF's C library only understands POSIX TZ
strings (`CET-1CEST,M3.5.0,M10.5.0/3`) through `setenv("TZ", …)` and `tzset()`. Generate a sorted table from a pinned
source (the posix_tz_db project's `zones.csv`) with a script, commit it, and look names up by binary search. An unknown
name means UTC, shown on screen as such, so the user knows why times are off.

**Why:** a few hundred rows cost little flash, need no network lookup, and carry daylight saving rules that a fixed
offset cannot. Pinning the source keeps the table the same until you choose to update it.

**Mistake it prevents:** a clock an hour off for half the year because the zone was stored as an offset, or a board
silently on UTC with nothing on screen to say so.

### Keep the last known time zone when a fetch fails, and ask again soon

When the time zone comes from a server, a failed fetch keeps the zone known so far (UTC only if none) and is tried
again after a short delay, not at the next reconnect. Fetch it again on every reconnect, since the user may change it.

**Why:** a connection that stays up for days never reconnects, so "retry at the next connect" can mean days on the
wrong zone.

**Mistake it prevents:** the clock and every schedule running on UTC for days after one fetch failed at start.

### Store daily schedules as minutes of the day, and handle ranges that cross midnight

Store a daily time as a minute of the day (0–1439) in local time. A range from `off` to `on` is a plain range when
`off < on` and wraps past midnight when `off > on` (23:00 to 07:00 is "from 23:00 or before 07:00"); decide and test
what equal times mean (here: never off). Test both sides of midnight and both edges of the range on the host.

**Why:** night-time ranges are the common case for a display, and the wrap is the one line that is easy to get
backwards.

**Mistake it prevents:** a sleep schedule from 23:00 to 07:00 that never turns the screen off, or turns it off all day.

### Fix "today" and "now" when a form opens, and never mix them with values computed live

A form that offers dates or times relative to now (TODAY, TOMORROW, "2 h from now") takes one snapshot of the moment
when it opens and computes every shortcut and every "is this filled?" check from that snapshot. Never compare a value
fixed at open with one computed from the live clock.

**Why:** a form can stay open across midnight. If one value is frozen and another follows the clock, they disagree
from that minute on, and the form shows two answers to one question.

**Mistake it prevents:** a due-date picker opened before midnight that, after midnight, shows TODAY and "2H FROM NOW"
both selected, because "today" moved on while "2 h from now" (fixed at open, already on the next day) did not.

### Give a relative shortcut its own date, and drop "relative" once the date changes

A shortcut such as "2 h from now" is a date and a time, not only a time: late in the evening it falls on the next
day. Store both when it is picked. If the user then picks another date, the time is no longer "2 h from now"; keep it
as a plain time, not as the shortcut.

**Why:** a relative shortcut is only true for the date it was computed with. Keeping its label on another day
promises something it is not.

**Mistake it prevents:** a task set at 23:00 to "2 h from now" saved for 01:00 today, 22 hours in the past, or a
shortcut still shown as selected on a date where it means something else.

### Decide how a date without a time is stored and read

An "all day" value has no time zone, but servers store it in different ways: as a date only, as midnight UTC, or as
midnight in the user's zone. Find out what each server you talk to writes, read each form back as a day without a
time on the right calendar date, and show it without a time. Test with a time zone far from UTC, where midnight UTC is
the previous evening locally.

**Why:** read as an instant, midnight UTC is 01:00 or 19:00 somewhere, and a date-only due turns into a timed one, or
moves to the day before.

**Mistake it prevents:** an all-day task showing as "today 00:00", or on yesterday's date, because its midnight was
read as a moment in time.

### Fire timed events only for moments reached while the clock is known

An alert, alarm or reminder fires when its moment is reached while the board runs with the local time known. At a
start, or when the time first becomes known, do not fire every event already in the past. A day without a time needs a
chosen hour to alert at (a setting such as "morning").

**Why:** a board that was off, or waiting for its first sync, would otherwise fire a burst of stale alerts the moment
the clock arrives.

**Mistake it prevents:** a wall of overdue alerts after every power cut, or an all-day task that alerts at midnight.

### Work out sunrise and sunset on the device

For anything that follows the sun (a night shift from sunset to sunrise), compute the times on the device with the
standard solar equations (NOAA's sunrise equations) for the local date and a stored location. Store the location in
the device; a server may offer it as a starting value, but do not keep it linked. Handle "no sunrise or sunset today"
(polar day and night) and "no location yet" by waiting.

**Why:** the maths is a few dozen lines, needs no network or data table, and gives the same answer every time. A
location rounded to whole degrees is within about a minute of sun time, more than enough for a display.

**Mistake it prevents:** a feature that stops working when an online sun-times service is down, or a night shift that
changes when the server's settings change.
