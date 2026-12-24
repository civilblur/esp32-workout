# Hardware bring-up

How to get a new ESP32-S3 touchscreen board from the box to a trusted, written-down description: what the chip
really is, which pin does what, how the display controller and the touch controller start, what the board has and
lacks, and how it talks to the computer. The goal is that every hardware fact is found once, checked on the board,
and written where the next person (or agent) looks before probing again.

## Rules

### Confirm the chip, flash and PSRAM before writing any configuration

Before the first line of configuration, read the module with `esptool.py flash_id` (it ships with ESP-IDF; it only
reads, and resets the board once). It reports the chip and its revision, the crystal, the flash size and whether
PSRAM is embedded. Set the flash size, flash mode and PSRAM mode from what it reports, not from the seller's listing.

**Why:** the flash size, the PSRAM mode (quad or octal) and the chip revision decide the partition table and several
`sdkconfig` options. A wrong guess either wastes flash or fails at boot in ways that look like software bugs.

**Mistake it prevents:** configuring from a product page. Listings for these boards are often wrong about the
screen, the memory or the variant.

### Build the pin map from several independent sources, and say how sure each row is

Collect the pin map from the vendor's schematic or demo when you can get it, and from at least two other projects
that run the same board (Espressif's display library, ESPHome, Arduino_GFX, community board files). Put the result in
one table and mark it as either seen working on your board or only cross-checked. Note where sources disagree in
naming even when they agree in effect, such as the order of the RGB data pins and the panel's colour-order bit.

**Why:** vendor downloads disappear and community pages mislabel signals. Agreement between independent working
configs is strong evidence; a single forum post is not.

**Mistake it prevents:** trusting one source, then losing a day to swapped red and blue, a mirrored image or a dead
touch panel caused by one wrong row.

### Copy the display controller's init sequence byte for byte

An RGB panel like the ST7701S needs a vendor-specific register sequence before it shows anything. Send it over the
controller's own configuration bus (for the ST7701S, 3-wire SPI with a 9-bit word whose first bit says command or
data), then hand the picture over to the 16-bit RGB parallel interface. Copy the sequence exactly from the vendor's
demo, keep it in its own file with its source, and do not tune values in it by hand. If your driver already sends
some commands itself (pixel format, display on), check that the copied sequence and the driver do not both send
them with different values.

**Why:** the sequence sets gamma, voltages and timing for one specific glass. A changed byte can give washed-out
colours, flicker or a blank screen, and nothing in the logs says why.

**Mistake it prevents:** "cleaning up" an init table, or mixing tables from two panel variants, and getting a screen
that almost works.

### Start with slow, known-good panel timing and raise it only after a clean check

Take the pixel clock and the sync pulse and porch widths from a working config for your board, and start with the
lowest pixel clock any of them uses. Raise it only after the screen has stayed clean for a while under load (Wi-Fi
busy, flash being written). Record the alternative timings other projects use, so a later change starts from known
values.

**Why:** an RGB panel is fed continuously from memory. A faster pixel clock leaves less time to refill the panel's
buffers, and the failures (shifts, glitches) show up only under load, long after the timing was changed.

**Mistake it prevents:** picking the fastest timing from a demo that never ran Wi-Fi, then chasing intermittent
glitches in the application code.

### Check every borrowed configuration option against your ESP-IDF version's driver source

When you copy an `sdkconfig` option from an example or a forum (especially the RGB panel options), read what it does
in the driver source of the exact ESP-IDF version you use. Write the reason for each non-default option next to it
in `sdkconfig.defaults`.

**Why:** driver behaviour changes between ESP-IDF releases, and an option that helps on one version can hurt on
another. The comment is what stops the next person from turning it back on.

**Mistake it prevents:** enabling an option because "everyone uses it for RGB panels" and getting a failure that only
appears weeks later under load.

### Reuse pins only through a planned hand-over

Boards like this often share pins between parts, for example the display controller's configuration SPI and the
micro SD card slot. When two parts share pins, use them in sequence: let the first finish and release the pins (the
`esp_lcd_st7701` component can send its init sequence and delete its SPI, keeping its chip select inactive), then
start the second bus. Write the sharing down in the pin map.

**Why:** two drivers that both think they own a pin produce noise on both. The panel sees the card's traffic as
commands, or the card bus fails.

**Mistake it prevents:** screen flicker or card errors whenever the card is read, caused by a panel bus left active on
the same wires.

### Make touch robust to its wiring and to a busy UI

Touch controllers often have address-select or reset pins that the board leaves unconnected. If the I2C address
depends on a pin level at power-up that you cannot control, probe every possible address and log which one answered.
Then read the controller on a small task of its own at a fixed short interval, and queue each touch's start and end,
so the UI sees every touch even when its own input read comes late. Read the finger count yourself if you need
gestures: a default touch read may ask the controller for one point only. In C++, fill the driver's configuration
struct field by field: some ESP-IDF component macros use designated initializers in an order that C++ rejects.

**Why:** with the address-select pin floating, the controller may come up on either address, so a fixed address works
on one unit and fails on the next. And the UI library reads input once per refresh: when a refresh is slow, a quick
tap can begin and end between two reads and never reach the UI.

**Mistake it prevents:** a touch panel that is dead on some boots with no log line saying why, and lost taps or
two-finger taps read as one finger, reported as "the screen sometimes ignores me".

### Bring the board up with a check screen that tests each part on the hardware

Before any application code, flash a small check that exercises each part and can be judged by eye: a label with the
resolution the firmware believes, a button that changes the backlight, touches in all four corners that land under
the finger, and a button that writes to flash in a loop while you watch the picture for shifts or flicker.

**Why:** each check isolates one part. Once the application runs on top, a wrong rotation, a swapped axis or a panel
that glitches during flash writes is much harder to tell apart from an application bug.

**Mistake it prevents:** building screens on a board whose touch is mirrored or whose picture shifts during flash
writes, and finding out only when the whole app misbehaves.

### Test a datasheet feature on the board before designing around it

A register in the controller's datasheet is not a feature of your board until you have seen it work there. Vendors
fix some settings in the init sequence or wire the panel in a way that makes a register do nothing. Try it in a
throwaway build, and write down the result either way.

**Why:** designing a feature on top of a hardware path that turns out to be inert wastes the design and the
implementation.

**Mistake it prevents:** planning colour correction, white balance or similar on a controller feature, then finding
it has no effect and rebuilding it in software late.

### Write down what the board has, and what it does not have

List every sensor and extra part with its status: present and how to read it, absent, or present but unverified.
Say what a reading measures (the ESP32-S3's internal temperature sensor measures the die, not the room). For parts
the board lacks, note how they could be added, for example an I2C sensor on the touch bus, with a check that its
address does not clash with the touch controller's.

**Why:** "does the board have a light sensor?" is asked again in every new conversation, and each time someone probes
or searches the web for it.

**Mistake it prevents:** showing the chip's die temperature as room temperature, or spending time probing for parts
that are not there.

### Know whether the board uses a USB-serial bridge or the S3's native USB

Check how the board's USB port reaches the chip. A USB-serial bridge chip and the ESP32-S3's native USB show up
under different device names and behave differently on reset; find out once and write it down. With a bridge, the
port's name can change with the computer's USB socket, so scripts must find the port rather than hard-code it. Many
bridge circuits reset the board whenever the port is opened, which means every log capture starts a new boot. Note
the manual way into download mode (hold BOOT, tap RST, release BOOT) for when automatic reset fails.

**Why:** every tool that flashes, reads logs or sends commands depends on these details, and getting them wrong looks
like a flaky board.

**Mistake it prevents:** a flash sent to a stale port name, or a log capture that is puzzling because opening the
port restarted the board.

### Record every hardware fact once, with how it was checked

Keep one hardware document with the board, the pin map, the display and touch settings and their sources, and a
short list of facts that must not be probed again. For each fact say how it was established (read with esptool,
seen on the board, cross-checked only). Keep the datasheets you rely on in the repository with a note on where in
each the parts you use are described.

**Why:** hardware facts are expensive to find and cheap to forget. Without a written record, each new session probes
the board again, sometimes with commands that reset it or disturb its state.

**Mistake it prevents:** the same question answered three times in three different ways, or a datasheet that is
offline exactly when it is needed.
