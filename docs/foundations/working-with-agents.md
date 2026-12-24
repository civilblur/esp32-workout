# Working with agents

How to run AI coding agents on firmware so their work adds up instead of starting over each session: the files they
read first, how the owner's choices and corrections are kept, the rules around the one board, and how work is shown
and reported. An agent starts each session knowing nothing of the last one, so whatever it must know has to be in the
repository, short and easy to find. The naming grammar, the glossary and docs that change with the code are in
[architecture.md](architecture.md); the checks an agent runs are in [testing.md](testing.md); the build queue and the
port lock are in [serial-and-debugging.md](serial-and-debugging.md).

## Rules

### Give agents one instruction file: what to read, the commands, the rules

Keep one short instruction file at the repository root that the agent tool loads at the start of every session (for
Claude Code, `CLAUDE.md`). Give it three parts: a reading list, each document with one line on when to read it; a
table of the command for every task (tests, checks, simulator, build, flash, boot check, driving the board); and the
rules that must never be broken (one feature per change, purity, threading, errors, UI copy, secrets, eFuses). Keep
the detail in the documents it points to.

**Why:** what is not in that file, or one step from it, a new session does not know. A short file is read in full; a
long one is skimmed.

**Mistake it prevents:** an agent that does not know the project's commands and invents its own way to build, flash
or check, or breaks a rule that sat in a document nothing pointed to.

### Keep a resume point, and update it whenever work stops

Keep one file that says where work stands: what is merged and on the board, the next approved step, what waits for
the owner, what is parked and why. A session reads it first after a restart, a context reset or a change of account,
and updates it at every stopping point, newest first.

**Why:** an agent's context ends without warning. Without a resume point, the next session rebuilds the state from
the git log and guesses which half-done branch matters.

**Mistake it prevents:** a session that picks up a branch the owner had dropped, or redoes work that was only waiting
for the owner's look.

### Log the owner's decisions with the reason, and never undo one without asking

Every choice the owner makes that the code alone cannot explain goes into a decisions log with its reason, newest
last: a word to use, a look chosen over a review's advice, a feature dropped, a limit accepted. An agent that finds
something that looks wrong checks the log first, and asks before a change that would undo a decision.

**Why:** many of an owner's choices look like mistakes from outside: an exception to a naming rule, a value that seems
arbitrary, a known flaw accepted. Without the reason next to them, the next tidy-minded agent "fixes" them.

**Mistake it prevents:** a clean-up that restores what the owner removed, renames what the owner named, or reopens
work the owner closed.

### Keep a map of where everything is, and search it before adding anything

Keep one file that lists every feature with its code and its spec section, and every asset, font, icon and tool with
its path. An agent searches the map, the assets and the code before saying something does not exist and before adding
something new, and adds a row when it does add one.

**Why:** agents are quick to build and slow to search. Without a map they add a second icon, helper or font for one
that already exists, or report a feature missing that is one folder away.

**Mistake it prevents:** duplicates that drift apart, and wrong answers to "do we have this?".

### Write the owner's corrections into the docs the first time

When the owner corrects an agent, put the correction where every later agent reads it: the spec, the instruction file,
the decisions log, the owner notes, or a list of facts not to probe again. Keep these notes in the repository rather
than in one agent's private memory, and keep each lesson next to its subject.

**Why:** a correction kept only in a conversation is lost when the context ends, and the owner has to give it again
to the next agent.

**Mistake it prevents:** the owner telling one agent after another the same thing about how a kind of page must look.

### Commit before a device job, and never go around the queue

Device builds and flashes go through the shared queue (see [serial-and-debugging.md](serial-and-debugging.md)), which
builds a commit, not the working tree. So an agent commits first, even a trial commit made only to see an effect on
the board. It never calls the build system's build or flash command directly, and it waits for a job without cutting
its output short.

**Why:** an agent that forgets that the queue builds the last commit tests the commit before its change, and reports
on code that was never flashed. A direct call fights other sessions for the port.

**Mistake it prevents:** a report of a fix checked on firmware that did not contain it, or a boot check that read the
old firmware because the agent's wait ended before the flash did.

### Write down what agents must never do, and back each rule with a check

Some actions cannot be undone: burning an eFuse, deleting the owner's data on the board or on a server, erasing the
whole flash. List them in the instruction file as rules whose only exception is the owner's word for that step, and
back each with a check where one exists: a build error on eFuse options (see [security.md](security.md)), a checker
rule against eFuse writes, tests that delete only what they created (see [testing.md](testing.md)), a backup before
risky work.

**Why:** an agent follows the rules it is given and the examples it finds. A config copied from an example or a
"quick win" from the web can burn an eFuse as easily as any other option, and a test can delete as easily as it
creates.

**Mistake it prevents:** a one-time bit burned by a copied option, or a board test that deleted one of the owner's own
alarms.

### Agree tricky rules as a table before the agent writes code

For behaviour whose result depends on order or time (a picker with shortcuts, a grace period, a gesture), have the
agent write the rules first as a table of named cases in the spec: the starting state, the action, the expected
result. The owner confirms or corrects the table; only then does the agent build it, as a pure model tested against
the table and every short sequence (see [architecture.md](architecture.md)).

**Why:** an agent asked to fix one reported sequence fixes that one and breaks another it did not think of. A table
shows the owner the whole rule in one read, before any code exists.

**Mistake it prevents:** a run of "fixed X, broke Y" changes to one picker, each found by the owner on the board.

### Show visual changes on a batch of real inputs, before and after

Before an agent calls a visual change good, it renders a batch of real inputs in the simulator before and after the
change, side by side, and shows the owner the sheet with a note of which items changed. One sample image is not
evidence. The sheets are described in [testing.md](testing.md); setting thresholds from the owner's verdicts in
[colour.md](colour.md).

**Why:** an agent's judgement of its own visual change is optimistic and rests on the case it was working on.

**Mistake it prevents:** a change approved on its best example that makes other real content worse.

### Get the owner's approval on screenshots before flashing a visual change

When a change is about how something looks, show the owner simulator screenshots first and flash the version they
approve. Changes to behaviour, fixes and checks need no such step when the owner treats flashing as cheap. Building a
new screen from approved mockups is covered in [ui-kit-and-input.md](ui-kit-and-input.md).

**Why:** a look is judged in seconds on a screenshot. A round of flash, look, tweak and flash again costs minutes each
time and leaves the owner's board running versions nobody approved.

**Mistake it prevents:** rounds of flashing for a layout the owner would have turned down on the first screenshot.

### Report done only for what is merged and on the board

"Done" means merged to the main branch, flashed and checked on the board. A report says separately what is merged and
flashed, what is only on a branch, and what was checked only in the simulator.

**Why:** work on a branch looks finished from inside the session. To the owner it does not exist until it is on the
device.

**Mistake it prevents:** a bug reported as fixed while the fix was still on an unmerged branch.

### Make replies easy to act on: one recommendation, clickable image paths

An agent's reply leads with what it wants to do and why, in one sentence, then only the details needed. It gives one
recommendation, not a menu of options, and names things exactly as the code and the owner do. Every screenshot or
image it mentions is a link with the full absolute path, so the owner opens it with one click.

**Why:** the owner reads many replies a day. A menu hands the decision back without the agent's judgement, and a bare
file name sends the owner searching through folders.

**Mistake it prevents:** replies that take longer to decode than the work took, and images nobody opens.

### Limit how many agents run at once, and let one of them own the board

Run a small, fixed number of agents at a time, one at a time when the owner asks, and pause the extra ones at a safe
point with a work-in-progress commit. Let one agent, the orchestrator, flash the board, from the main branch; the
others build but do not flash. When the owner asks for unattended work, the agents go through the queue of tasks in
order, make the calls themselves and state them in the report, instead of stopping to ask.

**Why:** agents share one board, one port and one owner's attention. More of them at once means more conflicts on the
board and more reports than the owner can read.

**Mistake it prevents:** two agents flashing different branches in turn, so nobody knows what the board runs, or an
unattended night spent waiting on a question.
