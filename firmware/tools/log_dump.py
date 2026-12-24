#!/usr/bin/env python3
"""Decodes the event log (GLOSSARY "Event log") from an image of the `log` partition, oldest record first.

    python3 -I tools/log_dump.py <partition image>

`tools/device.sh logs` reads the partition from the board over USB and runs this on it. The layout is the firmware's
(components/logbook/include/logbook/model/log_record.h): a ring of 4 KB sectors, each a 16-byte header (magic "LGBK",
sequence, format 1, CRC-32) and records (u16 text bytes, u8 kind, u8 flags, u32 time, u32 CRC-32, text). The head is
the sector with the highest sequence; reading starts at the sector after it. A record whose length or CRC is wrong
(torn by a power cut) ends its sector and is counted, not shown.

Each line: the time (local time of this computer for a Unix time; `up 1d02:03:04` for the uptime while the board's
clock was not set; `prev …` for a crash tail line, timed by the run that crashed), the kind, the text.
"""
import datetime
import struct
import sys
import zlib

SECTOR_BYTES = 4096
SECTOR_HEADER_BYTES = 16
RECORD_HEADER_BYTES = 12
RECORD_TEXT_MAX_BYTES = 160
SECTOR_MAGIC = 0x4B42474C
FORMAT_VERSION = 1
FLAG_UNIX = 0x01
FLAG_PREVIOUS_RUN = 0x02
KIND_NAMES = {
    1: "boot", 2: "crash", 3: "crash_line", 4: "wifi_up", 5: "wifi_lost", 6: "fetch_failures", 7: "clock_set",
    8: "setting", 9: "daily", 10: "restart", 11: "skipped",
}


def read_sector_sequence(sector):
    magic, sequence, version, crc = struct.unpack_from("<IIII", sector, 0)
    if magic != SECTOR_MAGIC or version != FORMAT_VERSION or crc != zlib.crc32(sector[:12]):
        return None
    return sequence


def read_records(sector):
    """(records, torn): the sector's whole records in order, and whether a torn one ended them."""
    records = []
    offset = SECTOR_HEADER_BYTES
    while offset + RECORD_HEADER_BYTES <= len(sector):
        length, kind, flags, time_s, crc = struct.unpack_from("<HBBII", sector, offset)
        if length == 0xFFFF:
            return records, False
        end = offset + RECORD_HEADER_BYTES + length
        if length > RECORD_TEXT_MAX_BYTES or end > len(sector):
            return records, True
        text = sector[offset + RECORD_HEADER_BYTES:end]
        if zlib.crc32(text, zlib.crc32(sector[offset:offset + 8])) != crc:
            return records, True
        records.append((kind, flags, time_s, text.decode("utf-8", errors="replace")))
        offset = end
    return records, False


def decode_image(image):
    """(records oldest first, sector count used, torn count)."""
    sector_count = len(image) // SECTOR_BYTES
    sectors = [image[index * SECTOR_BYTES:(index + 1) * SECTOR_BYTES] for index in range(sector_count)]
    sequences = [read_sector_sequence(sector) for sector in sectors]
    valid = [index for index, sequence in enumerate(sequences) if sequence is not None]
    if not valid:
        return [], 0, 0
    head = max(valid, key=lambda index: sequences[index])
    records, used, torn, last = [], 0, 0, None
    for step in range(1, sector_count + 1):
        index = (head + step) % sector_count
        sequence = sequences[index]
        if sequence is None or sequence > sequences[head] or (last is not None and sequence <= last):
            continue
        last = sequence
        used += 1
        sector_records, is_torn = read_records(sectors[index])
        records.extend(sector_records)
        torn += int(is_torn)
    return records, used, torn


def format_uptime(seconds):
    days, rest = divmod(seconds, 86400)
    return f"{days}d{rest // 3600:02d}:{rest // 60 % 60:02d}:{rest % 60:02d}"


def format_time(flags, time_s):
    if flags & FLAG_UNIX:
        return datetime.datetime.fromtimestamp(time_s).astimezone().strftime("%Y-%m-%d %H:%M:%S %Z")
    if flags & FLAG_PREVIOUS_RUN:
        return "prev " + format_uptime(time_s)
    return "up " + format_uptime(time_s)


def format_record(record):
    kind, flags, time_s, text = record
    return f"{format_time(flags, time_s):<23}  {KIND_NAMES.get(kind, f'kind {kind}'):<11}  {text}"


def main(argv):
    if len(argv) != 2:
        print("usage: log_dump.py <partition image>", file=sys.stderr)
        return 2
    with open(argv[1], "rb") as file:
        image = file.read()
    if len(image) < 2 * SECTOR_BYTES or len(image) % SECTOR_BYTES:
        print(f"log_dump: {argv[1]} is {len(image)} bytes, not a whole number of 4 KB sectors", file=sys.stderr)
        return 1
    records, used, torn = decode_image(image)
    for record in records:
        print(format_record(record))
    print(f"log_dump: {len(records)} records in {used} of {len(image) // SECTOR_BYTES} sectors, "
          f"{torn} torn record{'s' if torn != 1 else ''} skipped")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
