# Memory

How to divide an ESP32-S3's two memories, keep each above a floor, and size every buffer so the device never aborts
for lack of memory. The chip has a few hundred kilobytes of internal RAM; boards for touchscreens add several
megabytes of PSRAM, which is larger and slower and cannot do everything internal RAM can. On a busy UI both run short,
at different moments and for different reasons. These rules cover where each allocation belongs, budgets and floors,
checked allocations, big buffers and their peaks, fragmentation, and how to measure. What a failed allocation must do
instead of aborting is in [flash-and-crashes.md](flash-and-crashes.md); files, caches and the micro SD card are in
[storage.md](storage.md).

## Rules

### Keep internal RAM for what only internal RAM can do

Some memory must be internal: DMA buffers (an RGB panel's bounce buffers, SPI transfers), code and data used by
interrupt handlers, the stacks of tasks that read or write flash (NVS, partition reads), and Wi-Fi's static receive
and transmit buffers. Everything else (app data, models, lists, caches, text, images, the UI library's objects)
belongs in PSRAM. Ask for internal memory by capability flags (`MALLOC_CAP_DMA`, `MALLOC_CAP_INTERNAL`) wherever it is
needed, whatever the size, so the rule does not depend on the allocator's size threshold.

**Why:** internal RAM is the scarce one. After code, static data, stacks and the Wi-Fi driver, only a small heap is
left, and when it runs out it is the DMA and network allocations that fail, not the app's own.

**Mistake it prevents:** a screen that drifts or a network connection that drops because app data filled the memory
the panel and Wi-Fi need.

### Send everything else to PSRAM on purpose

ESP-IDF puts small `malloc` blocks in internal RAM first (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL`, 16 KB by default) and
only spills to PSRAM when internal RAM is full. Whatever allocates many small blocks first then takes all of internal
RAM. Lower the threshold, and route the big consumers to PSRAM explicitly: the UI library's allocator, the JSON
parser's hooks, TLS buffers, Wi-Fi's dynamic and lwIP buffers, the stacks of tasks that never touch flash
(`xTaskCreatePinnedToCoreWithCaps` with `MALLOC_CAP_SPIRAM`), and app containers (a `std::pmr` resource on PSRAM made
the default at start). For a library that insists on internal RAM, wrap its allocator or move its code out of IRAM
with a linker fragment.

**Why:** the size of a block says nothing about whether it needs internal RAM. Thousands of small strings from a
server reply are as happy in PSRAM, and measured moves of this kind cost no visible frame time.

**Mistake it prevents:** a data model that grows with outside input quietly taking every free byte of internal RAM at
boot, leaving Wi-Fi, TLS and the panel to live on the emergency reserve.

### Keep the internal reserve untouched and check fixed floors

Keep a slice of internal RAM that plain `malloc` cannot reach (`CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL`), so DMA and
explicit internal requests still succeed when the general heap is full. Then set a floor for each memory: the lowest
free internal RAM and the lowest free PSRAM the device may reach on its heaviest screen. Check the floors on every
boot check and every benchmark, and refuse a new feature whose fixed cost would push the lowest under its floor.

**Why:** a shortage below the floor does not fail at once. It fails at busy moments, which makes it look like random
bad luck: a download that fails when new content arrives, a connection that drops, a screen glitch.

**Mistake it prevents:** running on the reserve for weeks without knowing, and debugging "random" failures that are
really memory.

### Cap every allocation sized by outside data and check the room first

A network reply, a file, an image or a list from a server can be any size. Give each such allocation a written cap,
and before allocating, check that one block of that size is free and that some spare stays after it. Check by probing
(allocate the block and free it at once, which is constant time in ESP-IDF's heap) and by comparing the free total
with size plus spare; do not allocate the spare itself. Keep one table of every outside-sized allocation, its cap and
what happens when it does not fit.

**Why:** with exceptions off, a `std::vector` or `std::string` that cannot grow aborts the program. The check is the
only thing that turns a large input into a skipped feature instead of a restart.

**Mistake it prevents:** a restart on an unusually large reply or image, or a room check that briefly allocates the
spare and makes the heap's lowest-free mark report memory that was never used.

### Check every large allocation from the UI library

Allocations made through the UI library's allocator can fail too. Configure its assert handler to abort, so an
allocation inside the library that fails ends in a core dump and a restart rather than a frozen screen, and check the
result of every large buffer you request yourself (`lv_malloc`): on failure keep the old image, log once and try again
on the next refresh.

**Why:** the library's internal objects are small and can rarely be checked, but your own image buffers are large and
always can.

**Mistake it prevents:** a null image buffer written to, or a freeze inside the library, when PSRAM is short for one
moment.

### Give data that grows with outside input a budget and a compact form

Moving a growing data set to PSRAM is not enough; PSRAM runs short too. Measure what each item costs in memory,
including container slots, string headers and heap block overhead, give the whole set a budget, and store items you
rarely use in a compact form (a stub with only the fields you need, or one packed string). Release unused capacity
explicitly: build a new container of the exact size rather than trusting `shrink_to_fit`.

**Why:** the text of the data is often the small part. Structs with many strings and per-line vectors can cost ten
times the bytes of the text they hold, and a server's data only grows.

**Mistake it prevents:** a model that fit on the first day and takes every free byte a few months later, because its
size was set by the server, not by the firmware.

### Give every big buffer one owner and never copy it

A full-screen image is hundreds of kilobytes, and PSRAM holds only a few. Decode it once into one buffer, hand it on
as a shared, read-only pointer, and let every user read that buffer. When a library needs its input in another form
(aligned, another layout), feed it in small pieces through a small buffer instead of making a whole copy.

**Why:** each extra copy of a large image is a large allocation at the worst moment, usually right after a new one was
decoded.

**Mistake it prevents:** an abort from a copy that found no block, or a cache write refused for lack of room because
it first copied the image it was about to store.

### Free a page's big buffers when it hides

Pre-drawn frames, image copies and other large buffers that serve one page should exist only while that page shows:
allocate them when it opens and free them when it hides or loses its content. When a screen that needs a lot of memory
opens on top (an alert, a full-screen effect), let the pages underneath give their buffers back and fetch them again
afterwards.

**Why:** most screens are not on show most of the time. Memory held by a hidden page is memory the visible one cannot
use.

**Mistake it prevents:** a heavy screen that fails or aborts because the pages behind it still hold megabytes they are
not drawing.

### Never let two big PSRAM operations overlap

Most of the time PSRAM is fine; it runs out at peaks, when two large jobs happen at once (an image decode while a
page builds its frames, two halves of a redraw done together, a parse holding the file text, a parse tree and the
result at the same time). Find the peaks, and make large jobs take turns: a small "peak hold" that one job takes and
another waits for (with a timeout), or one part done after the other. Stream parsing so the text and a full tree are
never held together.

**Why:** the lowest free PSRAM is set by the worst overlap, not by the steady state. Removing one overlap gives back
as much as shrinking a buffer, at no cost in quality.

**Mistake it prevents:** a failure that happens only when a new image arrives while a page is opening, which no steady
measurement shows.

### Watch the largest free block, and keep big buffers few and long-lived

Free bytes are not the same as room: a 450 KB buffer needs one 450 KB block, and a heap of many free pieces cannot give
it. Prefer a few big buffers allocated once and kept, or a fixed pool of same-sized buffers, over repeated allocation
and freeing of differently sized large blocks. Log the largest free block at quiet moments (start, a measurement
window) to see fragmentation over days, and use a probe, not a heap walk, before each big allocation.

**Why:** a device that runs for weeks loads and frees large buffers thousands of times. Fragmentation shows as large
allocations failing while the free total still looks healthy.

**Mistake it prevents:** reading "2 MB free" and assuming a 450 KB image fits, then failing to allocate it.

### Never walk the heap in a regular code path

`heap_caps_get_largest_free_block`, `heap_caps_print_heap_info` and similar calls walk every heap block with
interrupts off, and searching the task list (`xTaskGetHandle`) holds the kernel's critical section. With thousands of
small blocks a walk takes milliseconds. Keep these calls to boot, a measurement window or a debug command. Room checks
probe one block; memory lines use the free and lowest-free counters, which are constant time.

**Why:** on an RGB panel the bounce-buffer refill has well under a millisecond. Anything that holds interrupts off
longer than that on the panel's core costs a frame.

**Mistake it prevents:** screen glitches that come and go with the amount of data in memory, traced only after weeks
to a memory check.

### Measure memory the same way every time, against a committed baseline

Build the measuring into the firmware: memory lines at start and whenever internal RAM moves by a few kilobytes (free,
lowest, PSRAM free, the UI library's share), a serial command that opens a window of N seconds and reports the lowest
of each memory over it (ESP-IDF's local minimum, no heap walk), and a line naming what was running when the low-water
mark fell. Then script a benchmark: fixed scenarios from a restart, several runs, minimum and median, compared with a
committed baseline within allowances. Change one thing at a time and record each result. Keep the conditions the same,
and note anything outside the firmware (media playing, a sync running) that changes the numbers. Try heavy diagnostic
options on their own before relying on them; some do not work on every ESP-IDF version.

**Why:** memory changes are small and noisy, and a single run proves nothing. A baseline with allowances turns "it
feels tighter" into a pass or a regression.

**Mistake it prevents:** a change that loses 30 KB going unnoticed until the next failure, or a false regression that
was really a different test condition.
