# UI kit and input

How to build the screens of a touchscreen device from one shared kit, move between them, and turn raw touches into
taps and swipes that do what the user meant. The rules cover design tokens and shared widgets, one layout per kind of
page, a navigator with a screen stack, a pure gesture model, the tap guard, screen-wide swipes and the UI library's
input quirks, a serial finger for scripted tests, UI copy from a spec, test ids taken from that copy, form and picker
patterns, and mockups signed off before building. Reading the touch controller reliably is in
[hardware-bringup.md](hardware-bringup.md) ("Make touch robust to its wiring and to a busy UI"); fonts and icons are
in [fonts-and-media.md](fonts-and-media.md); keeping redraws small is in [rendering.md](rendering.md).

## Rules

### Build every screen from a shared kit of tokens and widgets

Put the look in one UI kit component. Tokens are named constants for every colour, spacing step, border, corner,
font role, touch distance and timing (`kColorAccent`, `kSpaceMdPx`, `kTouchTargetPx`, `kTapSlopPx`). Widgets are
functions that build one part of a screen from tokens: a header, a button with its states, a list row, a toast, a
form, a picker. Screens are put together from widgets and use tokens only, never a raw colour or pixel value. Write
down which text colours may sit on which backgrounds, and give the kit a gallery screen in the simulator that shows
every widget in every state.

**Why:** a value defined in one place changes everywhere at once and cannot drift. Widgets that carry their own states
(pressed, busy, disabled) make every screen behave the same without each one re-implementing them.

**Mistake it prevents:** two copies of one value that disagree. A touch distance defined twice, once judged "more than"
and once "or more", gives a gesture that counts as a tap on one screen and not on another.

### Give each kind of page one layout, and open every such page through it

Decide the few kinds of page the device has (a settings page, a form, a picker, a full-screen app) and give each one
a single function in the UI kit that builds it: header with back and title, the framed list, section headers, the
bottom action. Every new page of that kind calls that function. Name the one deliberate exception, if there is one,
in the spec.

**Why:** users learn a layout once. A page assembled by hand from smaller widgets always comes out slightly different,
and each difference reads as a bug.

**Mistake it prevents:** each new settings page looking a little different from the last, and the same correction
having to be asked for again with every new feature.

### Open and close screens through one navigator with a stack

Have one navigator own every screen: `open_screen(screen, mode)` pushes a screen over the current one, replaces the
whole stack with a new root, or slides it in; `close_screen()` deletes the top screen and shows the one under it, and
does nothing on the root. Mark which root is the home screen. Put behaviour that concerns the whole stack in the
navigator, in one place: closing everything back to the home screen, an idle close, a screen that must not be closed
by a gesture. Log each open and close.

**Why:** with one owner, screens are deleted exactly once, back always returns to what was underneath, and "go home"
is a single call rather than knowledge spread across every screen.

**Mistake it prevents:** screens that leak because nothing deletes them, back buttons that land on the wrong screen,
and a "go home" that leaves a screen behind.

### Classify touches in a pure gesture model

Write the rules that turn a press into a tap, a swipe, a long press or nothing as a pure model: a press start, each
move, the release, and the limits passed in from the tokens. Give each gesture a clear test: a tap never left the tap
slop (once it leaves, it is not a tap even if it comes back); a swipe went far enough and more in its direction than
across it; an edge swipe started within a zone of the edge; a long press was held long enough without leaving the
slop. Make an edge swipe win over a page's scroll and cancel a press on a button under it. Keep the bottom edge's zone
narrow so an ordinary flick still scrolls. Ignore a page swipe from a touch that had two fingers down. Test the model
on the host.

**Why:** gesture rules are numbers and comparisons, easy to get subtly wrong and impossible to test by hand on every
screen. A pure model runs in host tests and is shared by every screen that needs it.

**Mistake it prevents:** a two-finger tap that switches the page, because the touch point jumps when the first finger
lifts and reads as a sideways swipe.

### Never let a drag end as a tap

LVGL sends `CLICKED` on release whenever no scroll started, however far the finger travelled. On a page that does not
scroll, a swipe therefore taps whatever it ends on. Add a tap guard on the input device: in the device's own event
callback, which runs before any object sees the event, drop the click of a press released the tap slop or more from
where it began (`lv_indev_stop_processing`). Leave the drag itself alone, so sliders, rollers and swipes still work;
only the click at the end goes.

**Why:** one guard on the input device covers every screen, including ones written later, without each button
checking how far the finger moved.

**Mistake it prevents:** a swipe across a page that does not scroll pressing the button under the finger as it lifts.

### Watch screen-wide gestures on the input device, and judge them on the release

A gesture that must work on every screen (go home, go back) belongs on the input device, not on each screen's
objects: added there with `lv_indev_add_event_cb`, it needs no code in any screen and takes no strip of any screen's
taps. In LVGL 9.2 an input device's own listeners receive `PRESSED`, `RELEASED`, `CLICKED` and the like, but never
`PRESSING`, so they see no moves. Judge such a gesture on `RELEASED` from the press point and the release point, then
call `lv_indev_stop_processing` so the release reaches nothing under the finger. If the gesture must follow the finger
while it moves, use an object, which does get the moves, and accept the area it takes.

**Why:** the library's input device events are not the object events; code written for one silently does nothing on
the other. Judging on release works with what the device listener actually gets.

**Mistake it prevents:** a swipe recogniser on the input device that waits for moves which never arrive, and so never
fires.

### Reserve the screen edges for system swipes, and say what each edge does

Decide once what each edge does and write it in the spec: for example, down from the top for the settings menu, up
from the bottom for the app drawer on the home screen and back to the home screen from anywhere else, sideways on the
home screen to change page. Keep screens' own gestures off those edges. List the screens a system swipe must not
leave, such as an alert that has to be answered through its own keys, and let them opt out through the navigator.

**Why:** users rely on the same edge doing the same thing on every screen. A screen that claims an edge for itself
breaks the habit and traps the user.

**Mistake it prevents:** a user unable to get home from deep in the settings without tapping back many times, or an
alarm dismissed by a stray swipe instead of its STOP key.

### Drive tests with fingers that are input devices, not with direct calls

In the simulator, add a simulated finger as a pointer input device, and drive scenarios through it (tap at a point,
drag from here to there) instead of calling scroll or click functions on objects. On the device, add a serial finger
the same way: a line such as `tap <x> <y>` or `drag <x1> <y1> <x2> <y2> <ms>` read on the console and played as a
pointer input. Each is a separate input device, so register every input-device hook (the tap guard, screen-wide
swipes) on each one, not only on the touch panel. Let the serial finger do nothing a real finger cannot, and log its
touches without coordinates.

**Why:** a fake finger runs the screen's real touch rules, including the UI library's own decisions about what scrolls
and what gets pressed. A direct call skips exactly the logic most likely to be wrong.

**Mistake it prevents:** a list that scrolls in a test calling `lv_obj_scroll_to_y` but not under a finger, or a
listener on the touch panel's input that never sees a scripted drag.

### Take every word on screen from the spec's copy table

Keep a copy table in the spec: every title, row, button, value format, error and note, written exactly as the screen
shows it. Code uses those words verbatim; a change to the wording is a change to the table first. Keep the words for
the product's key nouns fixed (the server's name, the device's name, log in rather than sign in), and add banned
spellings to the naming checker. A note on screen must be true and help the user; one that misleads does not ship.

**Why:** UI text written in code drifts, word by word, into three names for one thing. One table makes the wording
reviewable in one place and lets the owner change it without reading code.

**Mistake it prevents:** "HA" on one screen and "Home Assistant" on the next, "Sign in" beside "Log out", or a well-meant
note that tells the user something false.

### Use the copy on screen as the test id

Let test scripts find what to tap by the text the screen shows: a helper finds the first visible label with that text
and returns its centre, and the script taps there through the serial finger. Have every screen and sub-page log a line
when it opens, naming its title, so each step can check that it landed where it meant to, and stop the run on the first
step that did not. Give screens a short visible code (`NET-02`) where the design allows, as a stable name for docs and
scripts.

**Why:** the copy is already unique and fixed by the copy table, so it needs no second set of ids to keep in sync.
A test written as "tap DEVELOPER OPTIONS, tap TEST ALERT" reads like the user's steps, and breaks only when the user's
steps change.

**Mistake it prevents:** blind coordinate taps that land on the wrong row after a layout change and go on tapping
whatever is there.

### Make forms and pickers undoable, and show results on the control that started them

Give every page that edits something `CANCEL` at the top left and `SAVE` (or the primary action) at the top right, and
change nothing before `SAVE`. In a picker with shortcuts, keep a value the user set by hand as a row of its own while
the picker is open, so a shortcut tapped by mistake can be undone. Show an action's result where it was started: a
button shows busy, then success or failure, inside its own height, and takes no taps while busy so it never runs
twice. A result with nothing on screen to show it becomes a toast. After a failed form, keep what the user typed. A
setting that takes effect on the tap is an `ON | OFF` selector; one that needs a step first (drawing a pattern) is a
button that opens that step.

**Why:** on a small touchscreen, mis-taps are common and typing is slow. Undo, a clear result and kept input make a
mis-tap cheap.

**Mistake it prevents:** a date and time set with care lost to one stray tap on TODAY, an action run twice because its
button looked idle, or a password typed again after one wrong character.

### Mock up screens with the real UI code, and get sign-off before building behaviour

Before building a screen's behaviour, build its look with the real UI kit in the simulator, fed by scenario data, and
take a screenshot of each state (empty, loading, full, error, long text). Have the owner sign off on the screenshots,
and have the design reviewed for usability against the spec before showing it. Only then wire it to services. Keep the
scenarios afterwards, so the smoke check renders every state of every screen.

**Why:** a change to a mockup costs minutes; a change after the service, storage and tests are written costs a rebuild.
Mockups built from the real widgets are also the start of the real screen, not a drawing thrown away.

**Mistake it prevents:** a feature built, flashed and tested, then reworked because its screen was not what the owner
pictured.
