# References

Datasheets and vendor files for this board, kept here so agents can read them offline. Each file's source is
listed; the notes say where in it the parts this project uses are.

| File | What | Source |
| --- | --- | --- |
| `espressif-ST7701S_SPEC_ V1.4.pdf` | The display controller's datasheet (Sitronix ST7701S, v1.4, 2019-04, 308 pages) | Espressif's copy, `https://dl.espressif.com/AE/esp-iot-solution/ST7701S_SPEC_%20V1.4.pdf` (owner, 2026-11-25) |
| `guition-esp32-4848s040-specifications.pdf` | The board's specification (6 pages) | The vendor package as published in `github.com/NorthernMan54/ESP32-4848S040` (`2-Specification`) |
| `guition-esp32-4848s040-io-pins.xlsx` | The vendor's IO pin list | Same package (`5-IO pin distribution`) |
| `guition-esp32-4848s040-dimensions.jpg` | The board's dimensions | Same package (`3-Structure_Diagram`) |
| `espressif-esp32-s3-datasheet.pdf` | ESP32-S3 datasheet | Same package (`4-Driver_IC_Data_Sheet`); Espressif publishes newer versions |

Not kept here (links only): the GT911 touch controller's datasheet and the ESP32-S3 Technical Reference Manual
(Espressif's site). The board's pin sources are in `docs/HARDWARE.md`.

## ST7701S notes

The PDF's text streams are compressed: without a PDF tool, decompress its Flate streams with Python's `zlib` and read
the `(...) Tj` strings (how these notes were found).

- Command banks: `FFh` with `77 01 00 00 10` selects Command2 bank 0 (BK0), `… 11` BK1, `… 13` BK3, `… 00` back to
  the normal commands. Our init sequence: `components/board/src/adapter/st7701_init_sequence.inc`.
- BK0 gamma: `PVGAMCTRL` (`B0h`) and `NVGAMCTRL` (`B1h`), 16 bytes each (sections 12.3.2.1–2): one voltage gamma
  curve for all three colours.
- BK0 digital gamma (sections 12.3.2.3–5, pages ~265–267): `DGMEN` (`B8h`, 1 byte, `DGM_ON` in bit 3: on/off,
  default off), `DGMLUTR` (`B9h`, red) and `DGMLUTB` (`BAh`, blue), 130 bytes each: a lookup table over the levels
  0–255 at points P0, P4, P8 … P252, P255 with 10-bit values; green has none (the reference). Read the byte layout on
  those pages before writing a table: the command table lists full 10-bit values (`[7:0]`, `[9:8]`) for some points and only 2 bits for others.
- `WRCACE` (`55h`, section 12.2.36): content adaptive brightness and colour enhancement.
