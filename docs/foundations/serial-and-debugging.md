# Serial and debugging

How the computer talks to an ESP32-S3 board during development: line commands on the console UART, scripts that
drive the board and read its log, one USB port shared by many sessions, and logs and transfers that stay useful. Most
of it holds for any board with a USB-serial bridge; native USB differs in details (see
[hardware-bringup.md](hardware-bringup.md)). What serial commands may and may not do on a locked board is in
[security.md](security.md); core dumps and boot checks are in [flash-and-crashes.md](flash-and-crashes.md); the serial
finger and tapping a label by its text are in [ui-kit-and-input.md](ui-kit-and-input.md).

## Rules

### Give tools a small set of line commands on the console UART

Read the console UART raw from its driver on one small task: bytes up to a newline, a fixed line limit (a longer line
is dropped whole), each finished line parsed by pure functions and posted to the main loop as a job. Keep the commands
few and plain: a tap and a drag at points, a tap on a label by its text, a memory window, a dump of cached files,
setting a test account from the tools' secrets file, an unlock. Send no echo and no reply beyond the log lines a tool
waits for ("url set", "refused"). Keep the parsers in the pure layer, so host tests cover every command's format.

**Why:** a few line commands turn the board into something scripts can drive and measure, at almost no cost in
firmware. Text lines work with any serial tool, and pure parsers are tested like any other rule.

**Mistake it prevents:** screen tests that need a person to tap, or measurements that need a special build.

### Install the console UART's driver with a transmit buffer

Without a driver, each log call writes to the UART and waits until the bytes are out: at 115200 baud, about 11 bytes
a millisecond. A few hundred bytes of log from the UI task or a main loop job then hold the UI lock for tens of
milliseconds. Install the console's UART driver with a transmit buffer of a few kilobytes, from a task on the core
away from the panel's interrupt (see [rendering.md](rendering.md)), so a log call copies its line and returns. A
command reader needs the driver too.

**Why:** logging is the first thing added to find a slow frame, and unbuffered it makes slow frames of its own.

**Mistake it prevents:** a lock held for 66–84 ms once every ten seconds, which turned out to be the log lines that
reported the frame timing.

### Keep periodic diagnostics off until a tool asks for them

A transmit buffer only hides a burst smaller than itself. A diagnostics burst near the buffer's size (frame timing
every 10 s), plus any other line at that moment, fills it, and the next log call waits on the serial line again, on
whatever task logged: the drawing task. Log such lines only for a window a tool opens with a line command (a few
minutes, ending by itself), and keep the always-on log to short lines.

**Why:** the measurement must not be what makes the stutter it measures.

**Mistake it prevents:** a ~0.1–0.18 s hitch every 10 s in every animation, there in the firmware all along and
hidden by the very lines that would have shown it (measured: 3–4 long gaps a 30 s window with the lines on, 0–1 with
them off).

### Expect every port open to restart the board

On many boards with a USB-serial bridge, opening the port resets the chip through the auto-reset circuit, whatever
DTR and RTS are set to. Write every tool for it: open the port once, wait for the start line, do everything in that
one session (unlock, commands, the capture) and never open the port again just to send a command. If the board has a
lock screen, the tool unlocks it on the board's prompt with a secret read from a git-ignored file, once per boot, and
sends nothing more after a wrong answer, so it never spends tries.

**Why:** a tool that opens the port to send one command restarts the board and sends the command to its boot screen.
A lock that engages on every start makes every capture land on the lock screen.

**Mistake it prevents:** commands lost to a restart the tool caused itself, or every boot check reporting a locked
board.

### Drive the board by named steps, and stop at the first one that did not land

Write one script that takes a list of steps ("open the menu", "open SETTINGS then WI-FI", "tap SAVE", "type kitchen",
"watch 20 seconds") and runs them in one port session. It waits for the start and the unlock, wakes a dark screen
before the first touch, finds labels by their text (scrolling the list when a row is out of view), and after each
step waits for the log line that proves the step landed. It prints only what matters (steps, screens opened, errors,
redraw counts), keeps the full log in a file, and caps the total watching time.

**Why:** a script that checks each step can run unattended and fails with a clear message; a blind one taps on
whatever screen it reached. A short printout leaves an agent's context for the work.

**Mistake it prevents:** a first touch that only woke a dark screen, so every later step ran one screen behind, and a
script tapping on through screens it did not expect.

### Let only one process use the port at a time

Wrap every action that opens the serial port (a flash, a log capture, a core dump read, an erase, a backup, a
scripted run) in an exclusive lock on a file named after the port. A second user waits, printing who holds the lock,
up to a timeout. Use a lock the kernel releases when its holder exits or crashes (`flock`), so a killed tool never
leaves a stale lock behind.

**Why:** two programs on one serial port corrupt each other's bytes. A log capture during a flash breaks the flash,
and both fail in ways that look like hardware trouble.

**Mistake it prevents:** a flash broken by a log capture that another session started at the same moment.

### Run builds and flashes through one shared queue

Device builds are heavy and the USB device is one. Put builds and flashes from every session, worktree and repository
through one queue that runs one heavy job at a time. Let a job name a commit and build it in a fresh worktree, so what
is flashed is exactly that commit. Copy the outputs you need later (the ELF, the map, the dependency lock file) out of
the worktree before it is removed, and find the port before queueing, so a job never waits its turn only to fail.
Wait for the job in the foreground, never cut its output short, and exit with its exit code.

**Why:** two builds at once slow both, and two flashes at once break both. A job built from a commit also makes "what
is on the board" a commit hash rather than someone's working tree.

**Mistake it prevents:** a crash dump that cannot be decoded because its ELF went with the job's worktree, or a boot
check that read the old firmware because the wait was cut short while the flash went on.

### Make every script summarize its own log

A build, a flash, a boot capture or a test run writes thousands of lines. Have each script save the full log to a file
and print a summary: a few lines on success (ok, the app partition's free share, crash or not, the lowest memory
against the floors), only the error lines on failure, and the log's path last. People and agents read the summary and
open the log only when it is not enough.

**Why:** an agent's context is finite, and a person's attention more so. A long log hides the one line that matters
and pushes out the work.

**Mistake it prevents:** an agent tailing and searching a long build log in pieces to find one compiler error, or a
crash line scrolled past unseen.

### Frame bulk transfers so a stray log line spoils one item, not the run

The console carries the log and any data you dump over it, and log lines from other tasks land between your lines
(some libraries even write one log line in two pieces). Send bulk data in a frame per item: a header with the name and
byte count, data lines with their own prefix, an end line. On the computer, collect only the prefixed lines, check the
decoded size against the header, and skip an item that does not match instead of crashing or saving a broken file.
Keep the data lines out of the saved log.

**Why:** on a shared console, a log line in the middle of a transfer is only a matter of time. A frame with a size
turns it into one skipped item.

**Mistake it prevents:** a decode error that ends the whole run, or a corrupt file saved and later blamed on the
decoder.

### Price slow transfers, and keep them off workers the device needs

At 115200 baud the console moves about 11 KB a second, and base64 adds a third. A file of 100 KB takes about ten
seconds, and the task that sends it is busy all that time, along with everything that waits on that task. Run a dump on
a task whose pause is harmless, or on a task of its own reading through a small buffer; say in the tool's help what
the board cannot do meanwhile; refuse the dump on a locked board.

**Why:** a debugging command that stalls a worker changes what you are looking at.

**Mistake it prevents:** a board that stopped showing new album covers during a dump, because the dump held the
storage worker.

### Keep what you copy off the board in a lasting folder

Save copied data (files, captures) into a git-ignored folder that survives between runs and is shared by worktrees.
Add new items to it rather than emptying it first, and keep the name an item had on the board, so a later copy can
tell what it already has.

**Why:** copying over the console is slow, and the board's contents change: a cache evicts, a log ring wraps. What
was copied once may not be on the board next week.

**Mistake it prevents:** a folder emptied at every run, so the set a comparison was made on is gone, and every
comparison waits for a fresh copy.

### Give every board action one script, including reading a crash

Write one script with named actions for everything done to the board: build, flash, a log capture of N seconds,
reading and decoding the core dump with the ELF of the last flash, erasing only the settings, backing up and restoring
the whole flash. It finds the toolchain and the port itself, holds the port lock, and retries reads that a USB-serial
link can corrupt. People and agents call these actions, never the underlying tools with flags typed by hand.

**Why:** each action has details that are easy to get wrong by hand: which ELF decodes the dump, which partition holds
the settings, which port the board is on today. Written once in a script, they are right every time.

**Mistake it prevents:** a core dump decoded with the wrong ELF, the whole flash erased to reset one setting, or a
flash sent to a stale port name.
