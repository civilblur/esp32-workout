# Backlight and power

How to drive a touchscreen's backlight and decide, at every moment, how bright it should be. A display that runs
around the clock spends most of its life lit, dimmed or dark by rules: a brightness the user chose, a dim after no
touch, sleep hours, a presence sensor, alerts that must catch the eye. These rules cover the PWM itself, brightness
levels, the one function that picks the level, what may wake the screen and how bright, what the screen does while
dark, colour temperature at night, and what running always on costs the panel and the chip. Schedules that cross
midnight and what to do before the time is known are in [time.md](time.md); the presence sensor's connection is in
[connectivity.md](connectivity.md).

## Rules

### Run the backlight PWM above hearing, and test every level below full

Drive the backlight with a PWM frequency above the range of human hearing (25 kHz with the S3's LEDC timer: its
80 MHz clock gives up to 11 bits there, 80 MHz / 25 kHz = 3200 counts). Vendor examples often use 1 kHz. Listen at
every level below 100 %, including the auto-dim level, since full brightness and off have almost no edges and stay
silent. Make 100 % truly full on: at 11 bits that is a duty of 2048 out of 2048, because one less leaves a short off
pulse every cycle. Use the full resolution the frequency allows: a fade's steps near the dark end need it (below). Dim with the PWM, not with a black layer
over the picture. A frequency this high is also far beyond visible flicker and makes banding in camera shots less
likely; if the lowest levels look uneven at it, step down a little, never into the audible range.

**Why:** each PWM edge switches the LED current, and the inductor and ceramic capacitors in the backlight's supply
vibrate at the PWM frequency and its harmonics. At 1 kHz that is a high-pitched whine in the middle of hearing. A
black overlay instead wastes power and loses contrast.

**Mistake it prevents:** a board that whines whenever it dims, which looks like a random noise "after leaving
settings" or "after a while" because it starts exactly when auto-dim lowers the level.

### Give brightness a floor and coarse steps, and make the dim level relative

Offer brightness in coarse steps above a floor where the screen is still readable, apply a slider's value to the
backlight while it is dragged, and store it only on release. Define the dimmed level relative to the chosen
brightness (a fraction taken away, rounded to a step), never below a lowest level and always at least one step below
the brightness, so dimming is visible at every setting. Read any stored value that is not one of the steps as the
default. Turn each level into the LED's power on a perceptual curve, not a linear duty: the eye sees light on a curve,
so at 10 % of the power a screen still looks about a third as bright as full and low settings look too bright. Here:
power = 5 + 95 × ((level − 5) / 95)^2.2 above a 5 % lowest level, which keeps its power (`board/model/backlight_curve.h`,
from esp32-music-display, owner 2026-12-25). A fade then runs as a straight line in level, which the curve makes even
to the eye; at 11 bits no 100 ms step near the dark end takes more than 1.5 % of the light (8 bits gave visible 8 %
steps there).

**Why:** a fixed dim level is brighter than a low chosen brightness, so "dim" can brighten the screen. Storing on
every slider step writes flash dozens of times for one gesture.

**Mistake it prevents:** a screen that gets brighter when it dims, or a slider that wears flash and lags because each
step waits for a write.

### Decide the backlight level in one pure function with an ordered list of rules

Put every input (the sleep hours, a screen timeout, presence, auto-dim, the chosen brightness, a wake window) into
one pure function that returns the level, with the rules in a fixed order where the first that applies wins. Write
the order down and test it rule by rule on the host. Recompute on a short tick and on every change, and send a level
to the hardware only when it differs from the last one.

**Why:** these rules interact (does presence beat always-on? do the sleep hours beat presence?), and scattered `if`s
in event handlers give answers that depend on which event came last. One function with an order is readable, and a
test can state each priority.

**Mistake it prevents:** a screen that stays dark after a touch, or lights at night, because two handlers set the
backlight in the wrong order.

### Wake at the level the cause deserves: dim for a presence wake, full for a touch or an alert

Decide for each kind of wake how bright the screen comes on. Someone walking past (a presence sensor turning on)
lights the screen at the dimmed level wherever auto-dim applies; only a physical touch brings back the chosen
brightness. Alerts and alarms wake at the chosen brightness, because they are meant to catch the eye. Start the
auto-dim count from a touch or a deliberate wake, never from an arrival. Decide also what may wake the screen at all
during the sleep hours (an alarm always, a timer's end by a setting, music starting never), and write it down.

**Why:** at night, with auto-dim at its lowest, a presence wake at full brightness is a stark jump in a dark room,
and an arrival is not a request to use the screen. A touch is.

**Mistake it prevents:** someone walking into a dark room and being met by a full-brightness screen, or an alert that
appears at 5 % and goes unseen.

### Treat a missing presence value as unknown, and never go dark because a connection dropped

A presence sensor that reports through a server can be missing for many reasons: the server or Wi-Fi is down, the
session ended, the sensor reports `unavailable` or `unknown`. Then presence is unknown: neither vacant nor the last
state, and the screen works as without a sensor (the plain touch timeout, counted at the earliest from the moment
presence became unknown while the screen was lit; a dark screen stays dark until a touch). A real "vacant" turns the
screen off before any other rule keeps it on, since with no one there it need not stay on (owner, 2026-12-26; NERV OS
kept the last state instead). Let the sensor's own clear delay be the grace period rather than adding a second one.

**Why:** only an actual "nobody is here" should turn the screen off. A lost connection says nothing about the room, in
either direction: it neither empties the room nor keeps someone in it.

**Mistake it prevents:** a screen that goes dark in an occupied room every time the router restarts or the server
updates.

### Let a touch on a dark screen only wake it, through a full-screen overlay

While the backlight is off, put a black, full-screen layer on top that catches the first touch and wakes the screen,
so nothing under it is pressed. While the screen is only dimmed, a touch undims it and still reaches the control
under the finger. During hours when the screen should stay off, a waking touch opens a short window (tens of seconds),
and each touch while lit restarts it.

**Why:** a user touching a dark screen cannot see what is under their finger, so the touch must not act. A dimmed
screen is readable, so swallowing the touch there only costs a second tap.

**Mistake it prevents:** pressing play, skipping a track or changing a setting blind while trying to wake the screen,
or a wake window that closes while the user is still navigating.

### Show black while the backlight is off

When the backlight turns off, also draw the panel black (the dark screen's overlay does it), and redraw the content
when it turns back on. Stop animations that nobody can see while dark.

**Why:** an LCD with the backlight off still holds its last frame. An IPS panel showing the same still frame for hours
can keep a faint, temporary retained image. Black is the panel's rest state, and drawing nothing while dark costs
nothing.

**Mistake it prevents:** a ghost of the night's last screen visible the next morning, or the CPU and PSRAM busy all
night drawing frames for a dark screen.

### Ease colour temperature changes over minutes, and do them in software if the panel cannot

A night shift (a warmer picture at night) should change gradually: ease it in over a couple of minutes at the night's
start and back at its end, so nobody sees a jump. If the panel controller's own colour tables do nothing on your board
(test them first, see [hardware-bringup.md](hardware-bringup.md)), apply per-channel lookup tables to every area the
UI library flushes, and to any pixels you write directly. Skip the pass entirely while the colour is neutral, send new
tables only when they change, and expect a full-screen redraw on each change.

**Why:** a sudden colour change at a fixed minute is jarring and looks like a fault. A software pass costs time on
every drawn pixel, so it must cost nothing when not in use.

**Mistake it prevents:** a screen that turns orange in one frame at sunset, or a colour pass that slows every redraw
even with the feature off.

### Price always-on: LED hours, panel retention and chip temperature

A display that runs day and night lights its backlight for thousands of hours a year; LED backlights lose about half
their brightness over a few tens of thousands of hours. An LCD does not burn in like an OLED, but a fully static image
for hours can leave temporary retention on an IPS panel. Choose defaults with this in mind (a sleep schedule, auto-dim,
a slowly moving element on pages that never change), and log the chip's temperature with a warning above a threshold.
Count idle time in 64 bits: a 32-bit millisecond counter wraps after 49.7 days.

**Why:** the costs of always-on are slow and invisible: a dimmer panel after a year, a faint ghost, a chip running hot
in a closed case. Only defaults and logs catch them.

**Mistake it prevents:** a panel worn at full brightness all night because the defaults were "always on, 100 %", or a
timeout that fires once after 49.7 days untouched because the idle counter wrapped.
