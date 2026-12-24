#!/usr/bin/env python3
"""Short summary of a long log, so an agent reads a few lines instead of the whole log.

  tools/summarize_log.py device <log> [exit code]   a tools/device.sh job log (build, flash, ...)
  tools/summarize_log.py boot <log>                 a serial boot log (tools/boot_check.sh)
  tools/summarize_log.py step <log>                 any failed smoke step: its error lines
  tools/summarize_log.py check                      its own check on sample lines (run by tools/test-host.sh)

Prints at most ~20 lines and always ends with the log's path, for the rare case the detail is needed.
"""
import re
import sys

MAX_LINES = 12
# The memory floors: internal RAM's lowest (with the 32 KB reserve) and PSRAM's lowest seen in the memory lines.
INTERNAL_FLOOR_KB = 55
PSRAM_FLOOR_KB = 1024
# The largest block is only in the boot line (app_main.cpp: a heap walk runs with interrupts off). PSRAM's lowest is
# in the lines since Task 21; older logs give only its free bytes.
MEMORY_LINE = re.compile(r"memory [^:]*: internal free (\d+) \(lowest (\d+)(?:, largest block \d+)?; for malloc (\d+), "
                         r"lowest (\d+)\), PSRAM free (\d+)(?: \(lowest (\d+)\))?")
# The boot's own lines worth a look (main/app_main.cpp, shared/adapter/nvs_kv_store.cpp, logbook, the app's setup).
SAFE_START_LINE = re.compile(r"safe start \((\d+) crashes\)")
NOTE_LINES = (re.compile(r"nvs: erased and re-initialised.*"), re.compile(r"event log: .*"),
              re.compile(r"\d+ crashes in a row before the display started.*"))
SETUP_STEP_LINE = re.compile(r"setup step \w+")


def read_lines(path):
    with open(path, encoding="utf-8", errors="replace") as log_file:
        return [line.rstrip("\n") for line in log_file]


def get_unique(lines, limit=MAX_LINES):
    seen, kept = set(), []
    for line in lines:
        key = line.strip()
        if key and key not in seen:
            seen.add(key)
            kept.append(line.strip()[:220])
        if len(kept) >= limit:
            break
    return kept


ERROR_PATTERN = re.compile(r"error:|\bFAILED\b|fatal error|undefined reference|Traceback|AssertionError|ERROR: |"
                           r"\bfailed\b|^E\s|Error \d")
# A checkout's path before a file's repo-relative path in compiler output (shortened away). Set it to your checkouts.
WORKTREE_PREFIX = re.compile(r"/\S+?/(?:worktrees/[^/]+|[^/]+)/(?=components/|main/|tests/|sim/|tools/)")


def show_errors(lines):
    candidates = [WORKTREE_PREFIX.sub("", line) for line in lines
                  if ERROR_PATTERN.search(line) and not re.match(r"\s*\[\s*\d+%\] Building", line)]
    errors = get_unique(candidates)
    for line in errors or [line.strip()[:220] for line in lines[-8:]]:
        print(f"  {line}")


def summarize_device(lines, exit_code):
    size = next((line for line in reversed(lines) if "sibyl_os.bin binary size" in line), "")
    match = re.search(r"(0x[0-9a-f]+) bytes \((\d+)%\) free", size)
    free_text = f", app partition {match.group(2)}% free ({int(match.group(1), 16) // 1024} KB)" if match else ""
    done = next((line for line in reversed(lines) if line.startswith("== test-queue:")), "")
    flashed = any("Hash of data verified" in line for line in lines)
    if exit_code == 0:
        print(f"device job ok{free_text}{', flashed and verified' if flashed else ''} ({done.removeprefix('== test-queue: ')})")
    else:
        print(f"device job FAILED (exit {exit_code}) {done.removeprefix('== test-queue: ')}")
        show_errors(lines)


def summarize_boot(lines):
    # "last whole-screen invalidation from: Backtrace: ..." is a diagnostic (board.cpp), not a crash.
    crashes = get_unique([line for line in lines if re.search(
        r"Guru Meditation|panic|abort\(\)|assert failed|Backtrace:|stack overflow|LoadProhibited|StoreProhibited", line)
        and "invalidation from:" not in line and "reset reason:" not in line])  # a crash of the run before
    resets = sum(1 for line in lines if line.startswith("rst:"))
    errors = [line for line in lines if re.match(r"^\x1b?\[?[0-9;]*m?E \(\d+\)", line) or line.startswith("E (")]
    warnings = [line for line in lines if line.startswith("W (") or re.match(r"^\x1b\[0;33mW \(", line)]
    started = next((line for line in lines if "app started; free heap" in line), "")
    wifi = next((line for line in lines if "connected, address" in line), "")
    print(f"boot: {'CRASH' if crashes else 'no crash'}, {resets} reset(s), {len(errors)} error line(s), "
          f"{len(warnings)} warning line(s)")
    print("  " + (started[started.index("app started"):].strip() if started else "app did not report started"))
    wifi_text = wifi[wifi.index("connected, address"):].strip() if wifi else "not connected in the capture"
    print("  wi-fi: " + wifi_text)
    # The pattern lock and the auto-unlock (tools/serial_unlock.py): locked, sent, unlocked or why not.
    lock_lines = [re.sub(r"\x1b\[[0-9;]*m", "", line[line.index("pattern_lock: "):] if "pattern_lock: " in line else line)
                  for line in lines
                  if line.startswith(("unlock: ", "no .env pattern", "PATTERN_LOCK in "))
                  or re.search(r"pattern_lock: (locked|unlocked|wrong pattern)", line)]
    for line in get_unique(lock_lines, 4):
        print(f"  {line}")
    reset = next((line[line.index("reset reason:"):].strip() for line in lines if "app: reset reason:" in line), "")
    if reset:
        print(f"  {reset}")
    safe_start = next((SAFE_START_LINE.search(line) for line in lines if SAFE_START_LINE.search(line)), None)
    if safe_start:
        print(f"  {safe_start.group(0)}")
    for pattern in NOTE_LINES:
        note = next((pattern.search(line) for line in lines if pattern.search(line)), None)
        if note:
            print(f"  {note.group(0).strip()[:160]}")
    steps = [SETUP_STEP_LINE.search(line).group(0) for line in lines if SETUP_STEP_LINE.search(line)]
    if steps:
        print(f"  last {steps[-1]}")
    memory = get_memory_text(lines)
    if memory:
        print("  " + memory)
    for line in crashes:
        print(f"  {line}")
    for line in get_unique(errors, 6):
        print(f"  {line}")


def get_memory_text(lines):
    """The lowest internal RAM, RAM for malloc and PSRAM in the boot's memory lines, flagged under the floors."""
    samples = [MEMORY_LINE.search(line) for line in lines]
    samples = [match for match in samples if match]
    if not samples:
        return ""
    internal_kb = min(int(match.group(2)) for match in samples) // 1024
    malloc_kb = min(int(match.group(4)) for match in samples) // 1024
    psram_kb = min(int(match.group(6) or match.group(5)) for match in samples) // 1024
    low_count = sum(1 for line in lines if "low memory:" in line)
    flags = []
    if internal_kb < INTERNAL_FLOOR_KB:
        flags.append(f"internal under {INTERNAL_FLOOR_KB} KB")
    if psram_kb < PSRAM_FLOOR_KB:
        flags.append(f"PSRAM under {PSRAM_FLOOR_KB} KB")
    if low_count:
        flags.append(f"{low_count} low memory warning(s)")
    return (f"memory lowest: internal {internal_kb} KB (for malloc {malloc_kb} KB), PSRAM {psram_kb} KB"
            + (" — BELOW FLOOR: " + ", ".join(flags) if flags else ""))


SAMPLE_BOOT = """\
rst:0xc (RTC_SW_CPU_RST),boot:0x8 (SPI_FAST_FLASH_BOOT)
I (812) app: reset reason: panic, crashes in a row 3
W (813) app: safe start (3 crashes)
W (850) nvs: erased and re-initialised (new partition table)
I (901) logbook: event log: 1024 KB in the log partition; boot record written
I (1500) app: memory boot: internal free 120000 (lowest 110000, largest block 60000; for malloc 90000, lowest 80000), PSRAM free 7000000 (lowest 6900000)
I (1600) app: setup step language
I (1700) app: app started; free heap 7100000, safe start
I (31600) app: memory 30 s: internal free 100000 (lowest 99000; for malloc 70000, lowest 69000), PSRAM free 6000000 (lowest 900000)
"""


def check():
    """summarize_boot on SAMPLE_BOOT: the safe start, the notes, the last setup step and PSRAM's lowest under its floor."""
    import contextlib
    import io
    output = io.StringIO()
    with contextlib.redirect_stdout(output):
        summarize_boot(SAMPLE_BOOT.splitlines())
    text = output.getvalue()
    wanted = ["boot: no crash, 1 reset(s)", "app started; free heap 7100000, safe start", "safe start (3 crashes)",
              "nvs: erased and re-initialised (new partition table)", "event log: 1024 KB in the log partition; boot record written",
              "last setup step language", "reset reason: panic, crashes in a row 3", "memory lowest: internal 96 KB (for malloc 67 KB), PSRAM 878 KB",
              "BELOW FLOOR: PSRAM under 1024 KB"]
    missing = [line for line in wanted if line not in text]
    if missing:
        print("summarize_log check FAILED, missing:\n  " + "\n  ".join(missing) + "\noutput:\n" + text)
        return 1
    print("summarize_log check ok")
    return 0


def main():
    if len(sys.argv) == 2 and sys.argv[1] == "check":
        return check()
    if len(sys.argv) < 3 or sys.argv[1] not in ("device", "boot", "step"):
        print(__doc__.strip(), file=sys.stderr)
        return 2
    kind, path = sys.argv[1], sys.argv[2]
    lines = read_lines(path)
    if kind == "device":
        summarize_device(lines, int(sys.argv[3]) if len(sys.argv) > 3 else 0)
    elif kind == "boot":
        summarize_boot(lines)
    else:
        show_errors(lines)
    print(f"  full log: {path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
