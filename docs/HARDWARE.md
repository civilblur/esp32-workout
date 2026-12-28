> Copied from `/Users/caw/git/esp32-commute-simple/docs/HARDWARE.md` on 2026-12-24 (same board model). Its
> `components/...` paths are in that repo (and in `/Users/caw/git/esp32-music-display`), not here yet.

# Hardware

## Board

| | |
| --- | --- |
| Model | Guition ESP32-4848S040 |
| SoC | ESP32-S3 (QFN56), revision v0.2, 40 MHz crystal (dual-core, Wi-Fi, Bluetooth LE) |
| Flash | 16 MB, quad (QIO), 3.3 V |
| PSRAM | 8 MB embedded in the chip package (ESP32-S3R8, AP Memory 3.3 V), octal mode |
| USB | USB-serial bridge, not the S3's native USB; shows as `/dev/cu.usbserial-*` on macOS |
| Display | 4.0" IPS, 480×480, ST7701S, 16-bit parallel RGB; init over 3-wire SPI |
| Touch | GT911 capacitive, I2C |
| Backlight | PWM (LEDC) |
| Power | USB-C 5 V |

Chip, flash and PSRAM confirmed with `esptool.py flash_id` on 2026-11-12. Display, touch and pins are cross-checked
against four working configs (see Vendor package) and not yet confirmed on the board.

The screen is square, 480×480 (owner confirmed; the seller listing's "480 x 800" is wrong). The check screen in plan
Task 4 prints the resolution on first flash.

## Sensors and what the board doesn't have

Checked 2026-11-15, so no agent needs to probe again:

| Thing | Status |
| --- | --- |
| Chip temperature | **Yes**, the ESP32-S3's internal sensor (`temperature_sensor_*`, range set -10~80 °C). It measures the die, usually 40–60 °C, not the room. Shown as `TEMP` in the telemetry row |
| Room temperature, humidity, pressure, light, motion, microphone | **No.** Room temperature/humidity/pressure need an add-on I2C sensor (SHT40, AHT20, BME280) on the touch bus: SDA 19, SCL 45, 3.3 V (see Pin map); check its address doesn't clash with the GT911 (0x5D/0x14) |
| Wi-Fi signal (RSSI) | Yes, from the Wi-Fi driver |
| Bluetooth | Bluetooth LE only (no Classic, so no audio); not used yet (needs ~25–30 KB RAM for the controller) |
| Relays | Relay 1 on GPIO 40 (2/3 on GPIO 2/1 on the 3-relay variant); unused, not verified on this board |
| Speaker | **Not used: no speaker is connected for this project; the web app plays the rest alarm (owner, 2026-12-24).** Connector and amp, yes; silent until three 0 Ω links are moved. A 2-pin MX1.25 speaker connector behind an NS4168 I2S amp on GPIO 1/2/40, the relay pins (see Speaker below). The `beep` check command is on an unmerged branch |
| Micro SD card | Yes, SPI (see Micro SD card below) |

Device values the firmware can read cheaply (for slots and channels): chip temperature, Wi-Fi signal, uptime, CPU
load, RAM free, PSRAM free, frame rate, SD card free, cover cache size.

## Pin map

> **Cross-checked, not yet seen on the board.** Four independent working configs for this exact board agree on
> every row (sources below). The vendor's own schematic could not be fetched (see Vendor package). The owner check in
> plan Task 4 Step 5 confirms it on the hardware.

| Signal | GPIO |
| --- | --- |
| RGB DE / VSYNC / HSYNC / PCLK | 18 / 17 / 16 / 21 |
| RGB R0–R4 | 11, 12, 13, 14, 0 |
| RGB G0–G5 | 8, 20, 3, 46, 9, 10 |
| RGB B0–B4 | 4, 5, 6, 7, 15 |
| ST7701S 3-wire SPI CS / SCK / SDA | 39 / 48 / 47 |
| Micro SD card (SPI mode) CS / MOSI / CLK / MISO | 42 / 47 / 48 / 41 |
| ST7701S reset, DISP | not connected |
| GT911 I2C SDA / SCL (INT and RST not connected) | 19 / 45 |
| Backlight PWM (active high) | 38 |

In `esp_lcd` order the 16 data pins are D0–D4 = B0–B4, D5–D10 = G0–G5, D11–D15 = R0–R4 (RGB565, blue in the low
bits), with colour order RGB, as Espressif's and ESPHome's configs do. esp32-smartdisplay instead puts 11, 12, 13,
14, 0 in the low bits and sets the panel's BGR bit, which gives the same colours. HomeDing's page labels R and B the
other way round.

Other pins on the board, unused here: relay 1 on GPIO 40 (relay 2/3 on GPIO 2 / 1 on the 3-relay variant). The speaker's amp uses
the same three pins (below).

### Speaker

Owner, 2026-12-12: a speaker is plugged into the board's 2-pin MX1.25 speaker connector. What drives it:

| Signal | GPIO |
| --- | --- |
| NS4168 I2S BCLK / LRCLK / DIN (the ESP32's DOUT) | 1 / 2 / 40 |
| Amp enable | none (the NS4168 sleeps when its clocks stop) |

- The amp is an NS4168 (mono class D, I2S in). Send stereo frames with the same sample in both slots: a mono slot
  (a sample, then a zero) buzzes on it (jeromedontdev test suite).
- The three pins are shared with the relays (relay 1/2/3 = GPIO 40/2/1, active low). Three 0 Ω links beside the
  amp choose: R21–R23 route the pins to the amp, R25–R27 to the relays. A board with its links on R25–R27 stays silent
  until they are moved. **The vendor ships them on R25–R27 (relays)**: its package's `1-Demo/Operating
  instructions/Operating instructions.txt` opens with "The 4-inch screen relay and I2S audio are shared IO ports, IO1,
  IO2, and IO40. If audio is needed, the 0 ohm resistors R25, R26, and R27 should be moved to R21, R22, and R23." So a
  stock board is silent until the three links are moved (a solder job; afterwards the relays are off those pins).
- None of the three pins is used by the panel, the touch, the backlight or the SD card.
- `beep` (serial command; on branch `worktree-agent-a05c6c4ba143bedfe`, commit `907679e`, **not merged**): 1 s at 1 kHz, then three 0.3 s beeps at 2.5 kHz, about 70 % of full scale,
  48 kHz 16-bit stereo I2S (`components/board/src/adapter/speaker.cpp`, samples `board/model/alarm_tone.h`);
  `beep msb` and `beep pcm` send the same in the MSB (left-justified) or PCM short frame instead of Philips. The I2S
  channel is made for the sound and deleted after it, and the pins are reset (input, pull-up): nothing drives them at
  boot or between sounds. It logs `audio: 1 s at 1000 Hz + beep x3 at 2500 Hz, Philips I2S 48 kHz, …` and answers
  `serial: beep: …`.
- First try (2026-12-12/13): played (the writes take the sound's time) but nothing heard, with the speaker in the
  back's "Speaker MX1.25 2P" connector (the vendor's back view: "BAT MX1.25 2P" left, "MX1.25 4P" below; never plug a
  speaker into BAT: battery power, crackling). Expected, as the vendor ships the links on R25–R27.
- **The owner's board (photos, 2026-12-13):** U4 (the NS4168, 8 pins, below the "speak" connector P7, with L4/L5 and
  C27/C28) is fitted. The 0 Ω links sit on R26, R27 and R25 (bottom row, relay side); R22, R23 and R21 (the row above,
  amp side) are empty pads. So the amp gets no signal. To get sound, move each link straight up one row: R26 → R22,
  R27 → R23, R25 → R21 (or remove R25–R27 and bridge R21–R23); the relays then lose GPIO 1/2/40. A check without
  soldering: a multimeter on continuity from an R21 pad to the matching R25 pad shows which side reaches the ESP32.
- **Status: skipped (owner, 2026-12-13).** No sound until the links are moved. The `beep` code stays on its branch,
  unmerged; merge it once the owner has moved the links and heard the beep.

Sources: the vendor package as published in
[NorthernMan54/ESP32-4848S040](https://github.com/NorthernMan54/ESP32-4848S040) (`ESP32-4848S040/`): the operating
instructions above, its music demo (`1-Demo/Demo_Arduino/1_3_switch86_lvgl_music/…/player.h`: `I2S_DOUT 40`,
`I2S_BCLK 1`, `I2S_LRC 2`, ESP32-audioI2S, Philips stereo) and the NS4168 datasheet in `4-Driver_IC_Data_Sheet/`
(the package has no schematic); the vendor's IO pin list (`docs/references/guition-esp32-4848s040-io-pins.xlsx`:
IO1 `I2S-BCLK/L3`, IO2 `I2S-LRCLK/L2`, IO40 `IS2-DIN/L1`); [rzeldent platformio-espressif32-sunton](https://github.com/rzeldent/platformio-espressif32-sunton)
(NS4168; "relays and I2S audio are shared IO ports (IO1, IO2, IO40)"; move R25–R27 to R21–R23 for audio);
[LCD Wizard, speaker version](https://lcdwizard.com/boards/guition-4848s040-speaker) (NS4168, BCLK 1, LRCK 2, data
40); [HomeDing](https://homeding.github.io/boards/esp32s3/panel-4848S040.htm) (front board connectors: LiPo battery,
speaker, serial); [ESPHome device page](https://devices.esphome.io/devices/guition-esp32-s3-4848s040) (relays on 40,
2, 1, inverted); [jeromedontdev esp32-s3-4848s040-test-suite](https://github.com/jeromedontdev/esp32-s3-4848s040-test-suite)
(sounds through the board's I2S speaker); for the speaker variant with the back's "Speaker MX1.25 2P" connector:
[JRTax Guition-ESP32-S3-4848S040-audio](https://github.com/JRTax/Guition-ESP32-S3-4848S040-audio) (DOUT 40, BCLK 1,
LRCLK 2, no MCLK, NS4168, 48 kHz), [tbonesteakwithtartar ns4168-speaker](https://github.com/tbonesteakwithtartar/ns4168-speaker)
(same pins, "Speak" connector, links R21–R23 for the speaker, 48 kHz stereo) and
[yetto-tools NES-ESP32-4848S040](https://github.com/yetto-tools/NES-ESP32-4848S040) (the back view's connectors,
"P7 Speak", BCLK 1, LRCLK 2, DIN 40).

### Micro SD card

The slot is wired for SPI mode: CS 42, MOSI 47, CLK 48, MISO 41. MOSI and CLK are the ST7701S 3-wire SPI's SDA and
SCK, so the panel's init SPI is used only once: the ST7701S driver sends the init sequence and deletes it
(`enable_io_multiplex`, CS 39 left high so the panel ignores the card's traffic), and the card's SPI bus (SPI2, DMA,
20 MHz) takes the two pins afterwards (`components/board/src/adapter/sd_card.cpp`). No card-detect pin; no clash with
any other pin used here (41 and 42 are otherwise free; GPIO 41/42 are JTAG MTDI/MTMS only when JTAG is used).

Datasheets and the vendor's files (ST7701S, board specification, pin list, ESP32-S3): `docs/references/README.md`.

Sources, all for this board: [HomeDing board page](https://homeding.github.io/boards/esp32s3/panel-4848S040.htm)
(the SD table: CS 42, MOSI 47, CLK 48, MISO 41, "the display and the SD card are using the SPI bus"),
[NorthernMan54 ESP32-4848S040 README](https://github.com/NorthernMan54/ESP32-4848S040/blob/main/README.md) (the
vendor's pin list: IO41 `TF(D1)`, IO42 `TF(D3)`, IO47 `TF(SDA)`, IO48 `TF(SCK)`), and the
[Tasmota discussion #20527](https://github.com/arendst/Tasmota/discussions/20527) (same pins; freeing the panel's SPI
pins after init so the card can use them). Tasmota users saw screen flicker with the card on the same bus while the
panel's SPI stayed active; here that SPI is gone after init.

## Display configuration

| Setting | Value | Source |
| --- | --- | --- |
| Resolution | 480 × 480; rotation 0°, 90°, 180°, 270° in software (below) | all |
| PCLK | 12 MHz, data latched on the rising edge | vendor demo (Arduino_GFX), ESPHome |
| HSYNC pulse / back porch / front porch | 8 / 50 / 10 | vendor demo (Arduino_GFX), Sunton board file |
| VSYNC pulse / back porch / front porch | 8 / 20 / 10 | vendor demo (Arduino_GFX), Sunton board file |
| HSYNC, VSYNC idle level | high (`hsync_idle_low = vsync_idle_low = 0`), DE idle low | vendor demo, Sunton board file |
| Bus / pixel | 16-bit RGB565 on the bus; panel COLMOD `0x60` (RGB666), colour order RGB | all |
| ST7701S SPI | 3-wire, 9-bit (D/C bit), mode 0, 500 kHz | Espressif, Sunton board file |
| GT911 | I2C address 0x5D (0x14 tried as fallback), 400 kHz | Sunton board file, Espressif |
| Backlight | LEDC 11-bit (the most the 80 MHz clock gives at 25 kHz: 80 MHz / 25 kHz = 3200 counts), 25 kHz, 100 % = duty 2048 (fully on); each level goes through the backlight curve (`board/model/backlight_curve.h`) | Espressif used 1 kHz: audible whine below 100 % on this board (owner, 2026-11-15); 11 bits and the curve from esp32-music-display (2026-12-25) |

**Backlight whine (fixed 2026-11-15, owner: "inaudible now").** At 1 kHz PWM (Espressif's example value) the board
made a constant high-pitched noise whenever the backlight was below 100 %: silent with the screen off and at 100 %, back
whenever auto-dim lowered the level (which looked like "after leaving settings" or "after some time"; a tap undimmed it).
Cause: each PWM edge switches the backlight's LED current, and the inductor and ceramic capacitors in its supply
vibrate at the PWM frequency and its harmonics; 1 kHz is in the middle of human hearing. At 100 % there were almost no
edges, so no sound. Fix: 25 kHz (`kBacklightPwmHz`), above hearing. 100 % is duty 2^bits of 2^bits (fully on: one
less left a short off pulse every cycle).

**11 bits and the curve (2026-12-25, from esp32-music-display, the same board).** The LEDC runs at 11 bits (duty 0 …
2048), the most its 80 MHz clock allows at 25 kHz. Every level (the brightness, auto-dim, each step of the dim fade)
is turned into the LED's power by `board::to_backlight_power_pct`: 5 + 95 × ((level − 5) / 95)^2.2 above 5 %; 0, 5
and 100 % keep theirs (GLOSSARY "Backlight curve"; owner on esp32-music-display: low settings looked too bright on a
linear duty). Why 11 bits: the dim fade's 100 ms steps near the 5 % end must stay under 1.5 % of the light, and 8 bits
(steps of 8 % there) showed. Duties: 5 % → 102, 10 % → 105 (5.15 % power), 40 % → about 15 % power, 100 % → 2048. Not chosen: a black overlay for dimming (wastes power,
loses contrast) and hardware filtering (not needed). If the lowest levels ever look uneven or brighter than expected
(slow switching at short pulses), ~20 kHz is the fallback; don't go back to an audible frequency.

Other timings that also work on this board: Espressif's ESP32_Display_Panel uses PCLK 26 MHz with H 10/10/20 and
V 10/10/10 (pulse/back/front); ESPHome's `GUITION-4848S040` model uses 12 MHz with the same 10/10/20 and 10/10/10.
The ESPHome device page uses H 8/20/10 and V 8/10/10. Raise PCLK only after the owner check stays clean.

- ST7701S init sequence: `components/board/src/adapter/st7701_init_sequence.inc`, copied byte for byte from the
  vendor demo as published in Arduino_GFX (`st7701_type9_init_operations`, device `ESP32_4848S040_86BOX_GUITION`,
  with the vendor's "changed by manufacture" `CDh 00h`). The same 35 commands are byte-identical in Espressif's
  `BOARD_JINGCAI_ESP32_4848S040C_I_Y_3` (which leaves out `3Ah` and `29h`; the driver sends them) and in
  esp32-smartdisplay; ESPHome's `GUITION-4848S040` model is the same with `CDh 00h`.
- Framebuffers: two, in PSRAM, handed to LVGL as its draw buffers (`avoid_tearing`, direct mode); bounce buffer of
  15 lines (`480 * 15` px, two of them in internal DMA RAM, 28.8 KB).
- Rotation (`board::set_display_rotation_deg`, the `rotation_deg` setting in NVS `display`, Settings → SCREEN →
  Screen rotation since 2026-12-28; `docs/features/display.md` "Screen rotation"): the RGB interface always scans the panel
  the same way and LVGL draws straight into the framebuffers, so esp_lcd's `swap_xy`/`mirror` (which only apply when
  a separate buffer is copied in) cannot turn the picture. The board takes over esp_lvgl_port's flush and the
  panel's frame-end callback: at 0° nothing changes; turned, LVGL draws (direct mode, `lv_display_set_rotation`)
  into one more 480 × 480 frame in PSRAM (460 KB, allocated on first use), and at each frame's end the last frame's
  areas are copied row by row from the framebuffer shown (turned already) and this frame's are copied, turned, in 32
  px tiles, into the framebuffer not shown (~0.15 µs a pixel: PSRAM-bound), which is swapped in
  at the next frame start, so it does not tear. The flush only hands a framebuffer over; LVGL's flush wait callback
  waits for the swap before anything writes a framebuffer again, so the LVGL lock is free until then. Touch follows through LVGL. The port gets a control panel that
  ignores swap/mirror, so the ST7701S is never mirrored by command. The log line `rotation N: full redraw X ms
  (turning Y ms)` gives the cost of the first full redraw after boot and after each change.

### Avoiding screen drift

The panel's DMA never reads PSRAM itself: it sends two bounce buffers in internal RAM in turn (15 lines each, about
690 µs at 12 MHz), and at the end of each one its ISR copies the next 15 lines of the framebuffer from PSRAM into it.
When that ISR runs later than one bounce buffer's time (interrupts held off by Wi-Fi or a flash write, PSRAM busy with
LVGL drawing, a cover decode or the cover cache), the panel shows stale lines: a glitch, or the whole picture shifted
by one bounce buffer and wrapped round at the bottom.

How the driver gets back in step decides whether that is one bad frame or a shifted screen until reboot. ESP-IDF
5.5.1 (`esp_lcd_panel_rgb.c`) counts the bounce-buffer ends in a frame and picks the buffer to refill from that count.
Without `CONFIG_LCD_RGB_RESTART_IN_VSYNC` it compares the count with the expected one at each VSYNC, restarts the DMA
only after a frame that missed one, and sets the count back to 0: the next frame is right. With the option on, it
restarts every VSYNC but never sets the count back, so after one missed end it refills the buffer being sent instead
of the other one, for good: the picture stays shifted up by one bounce buffer, its top lines at the bottom. That was
the owner's "the screen moved outside and circles back at the bottom", seen once late ISRs got likely: since LVGL
allocates in PSRAM and the Wi-Fi code runs from PSRAM (`fix/internal-heap`), there is more PSRAM traffic and longer
stalls.

What prevents it, in `sdkconfig.defaults` and `components/board/src/adapter/board.cpp`:

```
CONFIG_SPIRAM_MODE_OCT=y
CONFIG_SPIRAM_SPEED_80M=y
CONFIG_SPIRAM_XIP_FROM_PSRAM=y           # code runs from PSRAM: a flash write does not stop the cache
# CONFIG_LCD_RGB_RESTART_IN_VSYNC is not set   # a missed refill costs one frame, not a shift until reboot
CONFIG_LCD_RGB_ISR_IRAM_SAFE=y           # the panel's ISRs run during flash writes
CONFIG_ESP32S3_DATA_CACHE_64KB=y
CONFIG_ESP32S3_DATA_CACHE_LINE_64B=y
```

- Bounce buffer of 15 lines (`kBounceBufferPx`), up from 10: the refill may be 50 % later before a line goes stale.
  It costs 9.6 KB more internal RAM (28.8 KB for both). The line count must divide 480 (12, 15, 16, 20, …); each
  step up costs 1.9 KB per line. 20 lines (+19.2 KB) would leave under 60 KB internal free at its lowest with a
  cover decoding, so it waits until internal RAM has room.
- No other interrupt at the bounce ISR's level on core 0: the console UART's driver is installed from core 1
  (`start_log_output_on_core_1`). On core 0 its interrupt (not in IRAM) held the refill off while log lines went
  out, and the bottom half glitched every ~10 s.
- **No heap walks or task-list searches in regular paths (2026-11-23).** `heap_caps_get_largest_free_block` walks
  every heap block with interrupts off, and `xTaskGetHandle` searches every task list inside the kernel's critical
  section. With the TODO app's ~400 tasks (thousands of small blocks) a walk took 3-10 ms and the stack log ~20 ms:
  lost frames at boot (the snapshot reads, the first memory check), on each Home Assistant message (the WebSocket's
  room check) and at each sync. Room checks probe instead (`shared::has_free_block`, `has_psram_block`,
  `get_psram_block_up_to` in `shared/adapter/heap_room.h`: one O(1) allocation, freed); the memory lines leave the
  largest block out after start; the stack line is logged once a boot. Moving the panel to core 1 was tried and made
  it worse (a lost frame every ~5 s). Measured: 1-7 lost frames in the first 10 s of each boot and 1-2 per 20 s after,
  now 0.
- Next steps if glitches still show (one bad frame now and then): Wi-Fi IRAM options back on (up to 18 KB internal),
  or start the panel from a task on core 1, so its ISRs are away from Wi-Fi's on core 0.

## Vendor package

Guition / Sunton (vendor JCZN, "Jingcai" in Espressif's board list) package `4.0inch_ESP32-4848S040.zip`, linked
from HomeDing as `http://pan.jczn1688.com/pd/1/ESP32 module/4.0inch_ESP32-4848S040.zip`. On 2026-11-13 that URL
returns the "GUITION-DISK" web app instead of the zip, so the schematic and demo were not read directly. The pin map,
timing and init sequence above come from these sources for this exact board, which agree:

| Source | What it gives |
| --- | --- |
| [Espressif ESP32_Display_Panel, `BOARD_JINGCAI_ESP32_4848S040C_I_Y_3.h`](https://github.com/esp-arduino-libs/ESP32_Display_Panel/blob/master/src/board/supported/jingcai/BOARD_JINGCAI_ESP32_4848S040C_I_Y_3.h) | pins, init sequence, SPI/I2C/backlight settings |
| [Arduino_GFX `Arduino_GFX_dev_device.h`](https://github.com/moononournation/Arduino_GFX/blob/master/examples/PDQgraphicstest/Arduino_GFX_dev_device.h) (`ESP32_4848S040_86BOX_GUITION`) and [`Arduino_RGB_Display.h`](https://github.com/moononournation/Arduino_GFX/blob/master/src/display/Arduino_RGB_Display.h) (`st7701_type9_init_operations`) | vendor demo pins, timing, init sequence |
| [rzeldent `esp32-4848S040CIY1.json`](https://github.com/rzeldent/platformio-espressif32-sunton/blob/main/esp32-4848S040CIY1.json) and [esp32-smartdisplay `esp_panel_st7701.c`](https://github.com/rzeldent/esp32-smartdisplay/blob/main/src/esp_panel_st7701.c) | pins, timing, polarity, GT911 address, init sequence |
| [ESPHome `mipi_rgb` model `GUITION-4848S040`](https://github.com/esphome/esphome/blob/dev/esphome/components/mipi_rgb/models/guition.py) and [device page](https://devices.esphome.io/devices/guition-esp32-s3-4848s040) | pins, PCLK, init sequence |
| [HomeDing board page](https://homeding.github.io/boards/esp32s3/panel-4848S040.htm) | pins, relays, SD card, vendor zip link |
