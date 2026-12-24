# Flash and crashes

How to lay out the flash, keep room for the firmware to grow, and make sure every crash leaves evidence and ends in a
restart rather than a frozen screen. It covers the partition table, updates, core dumps, watchdogs, crash loops and
the check to run after every flash. Memory budgets and checked allocations are covered in more depth in
[memory.md](memory.md).

## Rules

### Plan the partition table on day one, with room for everything you will add

Write a custom partition table before the first real feature, using the whole flash. Give the app partition generous
room, add a core dump partition from the start, and decide early which data gets its own partition (settings, a
cache, large read-only tables). Watch the free space the build reports for the app partition, and treat a shrinking
margin as a design question, not a surprise.

**Why:** moving partitions later changes their offsets, which means a full reflash over USB and the loss of whatever
the moved data partitions held. Adding a partition at the end of the flash is easy; growing one in the middle is not.

**Mistake it prevents:** an app image that no longer fits, or a table rearranged three times in the first weeks, each
time erasing settings and caches on the board.

### Decide about updates over Wi-Fi before you fix the layout

Over-the-air updates need two app partitions of the full app size plus an `otadata` partition. If you might ever
want them, reserve that space in the first partition table, even if the update code comes later. If you decide
against them, write that down, together with what it rules out.

**Why:** the choice decides how much of the flash is left for data, and changing it later means a new partition table
and a full USB reflash of every board in use.

**Mistake it prevents:** a device mounted on a wall that can only be updated with a cable, because the flash was laid
out for one app slot.

### Put large read-only data in its own partition, not in the app image

Big tables (a fallback font with many thousands of glyphs, lookup tables, images, animation frames worked out ahead)
belong in a data partition of their own, written by the normal flash command and read in small pieces when needed.
Make the build fail when the data no longer fits its partition. Read with the flash driver (`esp_partition_read`) in
pieces of about 1 KB when the destination is in PSRAM: the driver bounces each read through an internal-RAM buffer as
big as the read (up to 16 KB). Don't map the partition (`esp_partition_mmap`) for data read while anything may write
the flash, unless the flash's auto suspend is on.

**Why:** with `CONFIG_SPIRAM_XIP_FROM_PSRAM`, which RGB panel projects use to keep the picture steady during flash
writes, the whole app image's code and read-only data are copied into PSRAM at boot. Every byte of a table built into
the firmware then costs PSRAM as well as flash. A separate partition costs only flash, plus whatever you read from it.

**Mistake it prevents:** a large built-in table quietly taking a megabyte or more of PSRAM, leaving too little for the
work PSRAM is there for.

### Turn on core dumps to flash, and keep the ELF of every flash

Add a `coredump` partition and enable `CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH` with the ELF data format. On a panic the
firmware writes the crashed task, its backtrace and every task's stack to that partition; a normal boot only reads
it, so it costs no flash wear in normal use. Decode it with `esp-coredump` and the exact ELF that was flashed. Copy
that ELF somewhere safe on every flash, because a dump can only be decoded reliably with the ELF it came from.

**Why:** a crash on a device in daily use usually happens when nobody has a serial monitor open. The core dump is the
only record, and it is useless without the matching ELF.

**Mistake it prevents:** a crash report that says only "it restarted", or a core dump that cannot be read because the
ELF was overwritten by the next build.

### Turn every hang and fatal error into a core dump and a restart, never a freeze

Subscribe the main loop to the task watchdog, feed it after each job, and set `CONFIG_ESP_TASK_WDT_PANIC` so a hang
panics instead of only printing. Make your libraries' fatal handlers call `abort()` instead of spinning forever: some,
like LVGL's default assert, stop in an endless loop. Add a short pause before the restart after a panic, so a crash
on every boot cannot rewrite the core dump partition several times a second.

**Why:** a panic writes a core dump and restarts; a spin or an unwatched hang leaves a frozen screen until someone
pulls the power, with nothing in the log.

**Mistake it prevents:** a device found frozen in the morning, with no way to tell what stopped it.

### Count crashes in a row and start safely after a few

Keep a count of crash resets in a row in RTC memory, which survives a reset but not a power cut. Count panics,
watchdog resets and brownouts; reset the count on any other reset and after a few minutes of normal running. Because
RTC memory that is not initialised at boot starts as noise, guard the count with a marker value. After a small number
of crashes in a row (three is reasonable), start in a safe mode: display and touch only, no stored settings, network
or storage, a screen that says what happened, and a way to retry a normal start and to read the crash summary from
the core dump. If the crashes happen before the display starts, wait instead of restarting forever.

**Why:** a stored setting or file that crashes the firmware will crash it on every boot. Without a safe start, the only
way out is a USB cable and an erase.

**Mistake it prevents:** a crash loop that runs unseen for days, wearing the flash, with no way for the user to see
or break it.

### Never let a failed allocation abort

With C++ exceptions turned off, a `std::vector` or `std::string` that cannot get memory aborts the program. Cap every
allocation whose size comes from outside data (network replies, files, images) and check that a block of that size
is free before you allocate it. When it does not fit, skip the work, log one warning and show a placeholder or a
simpler version. Keep the abort-and-restart path only for library allocations you cannot check.

**Why:** a large reply, a big image or a fragmented heap is a normal event on a device that runs for weeks, not a bug.
It should cost one feature for a moment, not a restart.

**Mistake it prevents:** a restart on every unusually large network reply or image, which looks to the user like a
random crash.

### Run a boot check after every flash

After each flash, capture the serial log for half a minute or so and reduce it to a few lines: whether it crashed
(panic, abort, failed assert, stack overflow), how many resets, the error lines, free and lowest internal RAM and
PSRAM against your floors, and whether Wi-Fi connected. Treat any crash, new error or memory below the floor as a
failed flash, even if the screen looks fine.

**Why:** many failures do not show on the screen in the first seconds: a background task that crashes a minute in, a
memory dip below the floor, an error that only logs. A fixed summary catches them every time at no effort.

**Mistake it prevents:** a change reported as done because the screen came up, while the log showed a crash and a
restart.

### Log why the board started, and its health over time

At boot, log the reset reason (power on, software, panic, watchdog, brownout) and the crash count. While running, log a
health line at a fixed interval: uptime, free and lowest internal RAM and PSRAM, chip temperature, crashes in a row.
Avoid heap walks in these lines on a device with an RGB panel: finding the largest free block walks the heap with
interrupts off.

**Why:** problems on a device that runs around the clock grow slowly. A health line every few minutes shows a
falling low-water mark or a rising temperature days before it becomes a crash.

**Mistake it prevents:** a weekly crash with no trend to explain it, because memory and temperature were only logged
at boot.

### Back up the whole flash before risky work, and erase only what you mean to

Before work that could lose data the user set up on the board (settings, stored lists, alarms), read the whole flash
to a file. Read it in pieces with retries, because some USB-serial links drop bytes on long reads. To reset settings,
erase only the settings partition rather than the whole flash.

**Why:** the board holds the user's own data, and a test or an erase can destroy it in seconds. A backup turns that
into a restore instead of an apology.

**Mistake it prevents:** a full `erase-flash` to clear one setting, or a board test that deletes the user's real data
with no copy to restore from.
