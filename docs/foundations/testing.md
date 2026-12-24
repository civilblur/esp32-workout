# Testing

How to check firmware for an ESP32-S3 touchscreen so that most mistakes are caught on the computer in seconds and the
board is the last step, not the first. These rules cover unit tests of the pure code (run with sanitizers), fuzzing the
parsers of outside data, a desktop simulator that runs the real UI, one smoke check for everything the computer can
check, the checks that need the board, and tests that run on a board someone uses every day. The purity rule that makes host tests possible is in
[architecture.md](architecture.md); boot checks and core dumps are in [flash-and-crashes.md](flash-and-crashes.md);
the memory benchmark is in [memory.md](memory.md); the serial tools that drive the board are in
[serial-and-debugging.md](serial-and-debugging.md).

## Rules

### Unit-test the pure code on the computer, with a fake for every port

Build every model and service file, and the app's pure flow logic, into one test program for the computer. Use a
small test framework (doctest is a single header), the same JSON library the device uses, and a folder of fakes: a
clock, a scheduler, a key-value store, an HTTP client, a WebSocket, a Wi-Fi radio. Tests never open a socket, a file
or a real timer; time moves when the test moves the fake clock. Pin the framework and libraries with their checksums,
and share the downloads between worktrees so a fresh checkout builds its tests in seconds.

**Why:** tests that run in seconds get run before every commit; tests that need the board or the network get skipped.
A fake clock also makes time rules (backoff, grace periods, schedules across midnight) testable without waiting.

**Mistake it prevents:** rules checked only by hand on the board, where a retry rule or a midnight case is seen once
a week, if ever.

### Run the unit tests with AddressSanitizer and UndefinedBehaviorSanitizer

Give the host test build an option that compiles everything with `-fsanitize=address,undefined
-fno-sanitize-recover=undefined -fno-omit-frame-pointer`, in its own build folder, and have the smoke check use it. An
out-of-bounds read, a use after free or a signed overflow then fails the test that runs into it, with the line. If the
sanitized run is much slower than the plain one, keep the plain one as the quick default before a commit.

**Why:** the device has no such checks: a small overflow there corrupts memory silently and shows up later as an
unrelated crash, if ever. The same pure code on the computer can be checked for free.

**Mistake it prevents:** an index one past a row buffer that passes every test (the byte after it happens to be
harmless) and corrupts a neighbour on the board.

### Fuzz every parser of outside data on the computer

Write a fuzz target for each piece of your own code that reads bytes from outside (image decoders, header checks,
reply parsers): a function that takes any bytes and runs the parser the way the device does, with working memory
exactly the size the parser asked for (an overrun hits the sanitizer's red zone), a budget like the device's, and
checks of its promises (rows in order and the promised width, strings within their caps). Build it with libFuzzer and
both sanitizers (Homebrew's llvm has libFuzzer; Apple's clang does not), seed it from real inputs (test fixtures, a
few real files remade small in every variant), and let it run minutes per target; flag hangs (`-timeout`) and big
allocations (`-malloc_limit_mb`) as failures. For a parser whose result is written back or stored (an edited record,
a cache file), check the round trip too: what it reads, written and read again, must read the same; such drift is
found only this way. Keep the targets and a runner that prints one line per target, and turn every bug found into a
short unit test with the input as a byte array.

**Why:** unit tests check the files you thought of; a fuzzer tries millions you didn't, and finds the overflow a
hostile file would use. Covers and replies from the internet are exactly such files.

**Mistake it prevents:** a decoder that handles every real cover and overflows on the first crafted one.

### Keep tests basic, and exhaustive only where a rule is tricky

Write a few short tests per rule: the normal case and the one or two cases the rule exists for. No end-to-end tests,
no sweeps of edge cases, no polishing of tests. The exception is a rule whose result depends on the order of user
actions or on time: there, write a table of named cases agreed with the owner, then walk every sequence of actions a
few steps long, as described in [architecture.md](architecture.md) ("Put fiddly interaction rules in a pure model").

**Why:** tests exist to catch a broken rule, not to prove the code. A large suite of brittle tests slows every change
and gets edited until it passes. Tricky rules are where the effort pays back.

**Mistake it prevents:** hours of edge-case tests on simple code, while the one picker that keeps breaking has none.

### Run the real UI code in a desktop simulator

Build a desktop program that links the same UI library version, the UI kit, every slice's model, service and UI code
and the app's wiring, with demo adapters in place of the hardware and servers: a pretend Wi-Fi radio whose networks
join or fail, a pretend server with users and media players, a clock that can be set. Render in the panel's colour
format, draw the top layers (toasts, overlays) into screenshots as the panel shows them, and keep the UI library's
configuration identical to the device's. Design and check screens there; the board is for timing, drivers and the
final look.

**Why:** a flash and a restart take minutes; a simulator run takes seconds and can be scripted. Screens built from
the same code look the same on the device, apart from timing.

**Mistake it prevents:** screens designed by flashing and looking, one tweak per flash.

### Name every screen state as a scenario, and render them all on every check

Give each UI state worth seeing a named scenario (`area.state`: empty, loading, full, error, long text, turned),
registered in one table per area. A headless mode runs each for a fixed time of simulated time and writes a PNG and an
index page. Fix the clock and any other changing input in a scenario, so its picture is the same at any hour. Let a
scenario check its own frames and fail the run when one is wrong (a list that does not scroll, a row left over). Script
walkthroughs the same way: touches, typing and events, with a screenshot after each step.

**Why:** a scenario costs a few lines and then checks that state on every run for the life of the project. Rendering
all of them catches a crash or an assert in a screen nobody opened this week.

**Mistake it prevents:** a change to a shared widget that breaks a screen three menus deep, found later on the board.

### Judge changes on sheets of real inputs, before and after

For a change that alters how real content looks (images, long titles, other scripts), feed the simulator a folder of
real inputs and render the chosen scenarios into one sheet: shots side by side with captions, a crop of the part that
matters at full size, a grid with variants in rows and inputs across, or one moment of an animation. Write each run to
its own folder, so earlier sheets and the links to them stay valid, and render the same set before and after the
change.

**Why:** a change judged on one or two sample images is judged on the easy cases. A sheet of thirty real ones shows
which get better, which get worse and which stay the same, in one look.

**Mistake it prevents:** a tweak that helps the sample image and quietly makes part of the real library worse, or a
comparison link that points at a sheet the next run overwrote.

### Run everything the computer can check with one quick command

Write one script that runs, in order: the unit tests, the naming and purity checker, the font glyph check, the tools'
own tests, the docs export check, and every simulator scenario. It prints one line per step, such as "unit tests ok
(600 test cases)". A failed step prints only its error lines and the path of its full log, then stops. Run it before
every commit; every person and every agent runs the same command.

**Why:** separate checks get skipped one at a time, each "only for this small change". One command with a short
output is cheap enough to always run, and its output fits in an agent's context instead of flooding it.

**Mistake it prevents:** a commit that passed the unit tests but broke the naming rules or a font glyph, or an agent
reading thousands of lines of build output to find one error.

### Test the tools that touch the board, without the board

Tools that talk to the device (an automatic unlock, log parsers, checkers) are code too, and a bug in them costs
board time or worse, such as spending a lock's tries. Write their logic as a module without the serial library, and
test it in the smoke check with a fake port and a fake clock. Test each checker on small samples of what it must
catch.

**Why:** a broken tool looks like a flaky board, and gets debugged on the hardware at the slowest possible speed.

**Mistake it prevents:** an unlock helper that resends a wrong secret after each restart until the board locks for
good, or a checker that silently passes everything.

### Know what the computer cannot check

Write down what the host tests and the simulator miss, and check those things on the device. The simulator has no
real timing, no drivers and not the device's memory; timed behaviour (grace periods, toasts over menus, smooth
animation) is checked in the device log. The host build does not compile device-only code and uses another compiler,
so every change gets a device build before it is called done (see [toolchain.md](toolchain.md)).

**Why:** green host checks feel like proof. Knowing exactly where they stop tells you when a device run is needed and
when it is not.

**Mistake it prevents:** a lost brace in a device-only file after a merge that passed every host check, or a timing
rule "tested" in a simulator that has no real timing.

### Check on the device in layers: build, boot check, a scripted run, then the owner

After the computer's checks, check on the device in a fixed order, cheapest first: a device build, a flash, a boot
check of the log (see [flash-and-crashes.md](flash-and-crashes.md)), and for a screen change a scripted run that goes
to the screen by its text, does the steps and watches the log for errors and redraw counts (see
[serial-and-debugging.md](serial-and-debugging.md)). The owner looks last. Give each layer one command and a short
summary.

**Why:** each layer catches what the one before cannot, and the cheap ones run first. The owner's time is the
scarcest, so it goes to what only a person can judge.

**Mistake it prevents:** the owner finding a crash the boot check would have shown, or checking by hand a step a
script could have checked.

### Let tests on the board touch only what they created

The board under test is usually also a device in daily use, with real settings, alarms and accounts on real servers.
Tests may create things and change them. They delete only what they created, found by something the test itself
recorded (the time it set, the address the server returned), never by position in a list. Never test an action that
deletes as a side effect (a move done as copy and delete) on real data, and back up the flash before risky work (see
[flash-and-crashes.md](flash-and-crashes.md)).

**Why:** "delete the first row" deletes the test's row only as long as the list is in the order the test assumed.

**Mistake it prevents:** a board test that added an alarm and then deleted the first row, which was the owner's own.

### Keep baselines in the repository, and move them only on purpose

A benchmark is only useful against a committed baseline (see [memory.md](memory.md) for the memory one). Store each
baseline with the commit it was measured on and the conditions that change its numbers. A run compares against it
within allowances and fails on a regression. Update the baseline only when a change is meant to move it, in the same
commit, with the reason written down; before calling a result a regression, check the conditions outside the firmware.

**Why:** a baseline rewritten whenever a run looks worse stops catching anything. One measured under other conditions
reports regressions that are not there.

**Mistake it prevents:** a false regression of hundreds of kilobytes that was the media playing during the run, not
the code.
