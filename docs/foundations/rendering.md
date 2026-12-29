# Rendering

How to drive an RGB parallel panel with LVGL on an ESP32-S3 so that moving things move evenly and the picture never
tears or glitches. An RGB panel has no memory of its own: the chip must send it every line of every frame, all the
time, while the UI library draws into the same slow PSRAM. Drawing is therefore expensive, and the panel's frame
beat, not a millisecond timer, decides when a change can show. These rules cover buffers and LVGL's modes, locking
the refresh to the panel's frame, which core does what, keeping redraws small, pacing animation, pre-drawn and baked
images, blending on an RGB565 panel, transitions, measuring frame timing and the cost of turning the screen. Where
the buffers' memory comes from is in [memory.md](memory.md); panel timing and the driver's restart options are in
[hardware-bringup.md](hardware-bringup.md).

## Rules

### Use two full framebuffers in PSRAM, drawn in direct mode and swapped at the frame end

Give the panel driver two framebuffers in PSRAM and hand both to LVGL as its draw buffers in direct mode. LVGL then
draws only the changed areas straight into the buffer the panel is not showing, and the two swap at a frame end, so
a half-drawn frame is never on screen. Feed the panel through two small bounce buffers in internal DMA RAM, refilled
from the framebuffer by the driver's interrupt, rather than letting the panel's DMA read PSRAM. Know the two costs
this setup brings: at the start of each refresh LVGL copies the previous refresh's areas from the shown buffer into
the other one (each changed pixel is read and written twice), and the refill reads the whole framebuffer through the
CPU's data cache many times a second.

Partial mode (small draw buffers, copied into a framebuffer by the flush) draws faster when its buffers are in
internal RAM, but internal RAM is the scarce memory, and a tear-free picture still needs two framebuffers and the
same sync.

**Why:** this is the standard tear-free setup for an RGB panel, and the one whose behaviour is best understood. The
costs are fixed; knowing them explains why every later rule is about drawing fewer pixels.

**Mistake it prevents:** tearing from drawing into the buffer being shown, or a design that spends the internal RAM
Wi-Fi and the bounce buffers need on draw buffers.

### Never hold the UI lock while waiting for the frame end

The flush callback should hand the finished framebuffer to the panel and return at once. Wait for the swap only when
LVGL is about to write a framebuffer again (LVGL 9's flush-wait callback, `lv_display_set_flush_wait_cb`), not inside
the flush. The picture stays tear-free, because LVGL still never writes the buffer the panel is reading.

**Why:** the common flush waits for the frame end inside the flush, holding the LVGL lock for most of every frame.
The main loop can then only take the lock at a frame start, which is exactly when animation steps and the next
refresh want to run, so any job of a few milliseconds pushes that frame's draw past its end.

**Mistake it prevents:** a UI that refreshes 25 times a second on a 42 Hz panel, with animation steps that land a
frame late at random.

### Lock the refresh to the panel's frame, and skip a frame rather than chain lateness

Drive the refresh from the panel's frame end, not from LVGL's own refresh timer. Let the frame-end interrupt wake a
small task that runs the frame's animation checks and then one refresh, right at the frame start. Give LVGL's own
refresh timer a period that never comes due. Then skip a frame start while the last swap is still under way, or when
it is handled so late in the frame that its refresh would run past the frame end; the next frame catches up.

**Why:** a 16 ms refresh timer drifts against the panel's frame, so some steps decided in one frame wait for a
refresh in the next. And a refresh that starts while the previous swap is pending must wait for it holding the lock,
which makes the next refresh late too, in a chain.

**Mistake it prevents:** about one step in six drawn a frame late even after the lock fix, and one slow frame turning
into a run of late ones.

### Keep core 0 for the panel's refill

The bounce-buffer refill must never wait longer than one bounce buffer's time, well under a millisecond. Pin the LVGL
task and the main loop to core 1, install every driver whose interrupt you add (a UART, a sensor) from a task on
core 1 so its interrupt runs there, and pin tasks that do TLS or other heavy work to core 1 as well. Leave core 0 to
the panel's interrupt and the Wi-Fi driver. Anything that turns interrupts off on core 0 for longer than a bounce
buffer costs a frame (see the heap-walk rule in [memory.md](memory.md)). Plain computation at a low priority (no
interrupts off, no driver of its own) is the exception that fits there: see "Move work that doesn't need the UI lock
to the other core", and watch the lost-refill counter when you add it.

**Why:** a late refill does not tear; it shows stale lines and shifts the rest of that frame by one bounce buffer,
which looks like a band of the screen jumping. The cause is whatever ran on core 0 at that moment, so it shows up at
the cadence of something unrelated to the screen.

**Mistake it prevents:** a glitch in the bottom half every few seconds, traced to log output, or flashing rows at the
rate of network messages, traced to a TLS task that the scheduler happened to put on core 0.

### Draw as few pixels as possible, and treat a full-screen redraw as a bug

Measure what a drawn pixel costs on your board and plan from that number. On a PSRAM-bound RGB setup a full-screen
redraw takes several panel frames, so nothing that moves can keep its beat while one runs. Invalidate only the area
that changed, keep moving parts small, and log every whole-screen invalidation with the caller's backtrace. Also
watch LVGL's invalidation buffer: when more areas are invalidated in one refresh than it holds (`LV_INV_BUF_SIZE`),
LVGL redraws the whole screen.

**Why:** the time of a refresh grows with its pixel count, and the worst refreshes, not the average, decide whether
steps land on time. A full redraw usually comes from a harmless-looking call on a large object.

**Mistake it prevents:** rounds of tuning animation steps that cannot help, because the real cause is a full redraw
several times every ten seconds.

### Never set a flag, text or style to the value it already has

Guard every setter on a visible object: compare with the current value and do nothing when it is the same. This
matters most for large objects (a page host, a screen-sized container), where one needless invalidation is a full
redraw. Do it in shared helpers so every caller gets it.

**Why:** LVGL invalidates on many setters without checking whether anything changed. In LVGL 9.2, removing
`LV_OBJ_FLAG_HIDDEN` from an object that is already shown redraws it, and so does setting a label to the text it
already has.

**Mistake it prevents:** a view refresh that runs on every server update and redraws the whole screen each time,
although nothing on it changed.

### Count animation steps in panel frames, and move whole pixels

Time every animation that runs while the screen is in use by the panel's frame count, not by milliseconds: a step
every N frames, a fixed whole number of pixels per step. When a check now and then runs late, put the animation where
the frame count says it should be (catch up) rather than pausing or skipping. When checks are late often, catching up
makes uneven steps (2 then 3 pixels), which reads as stutter: put the animation on a beat the checks can hold instead
(see "Step each animation when it is due, never by frame parity"). Use the same frame counter for every animation so
they can be staggered against each other.

**Why:** a millisecond timer rounds differently against each frame, so a marquee moved by a timer travels 0, 1 or 2
pixels a frame, which the eye reads as stutter. A step size in whole pixels at a fixed frame beat moves evenly. Small
steps every frame only look smooth once nearly every refresh lands on time, so fix the pipeline first.

**Mistake it prevents:** a scrolling title that stutters although its average speed is right, and an animation that
jerks after every slow frame because it waited instead of catching up.

### Step each animation when it is due, never by frame parity

When several animations share a screen, keep for each the frame it is next due from and step it on the first frame
check at or after that frame. Don't give them fixed slots like odd and even frames or `frame % 4 == 0`. Then choose
each animation's beat from where the frame checks actually land: if they come every 2 frames or later (a heavy redraw,
a turned screen), put every animation on a beat that is a multiple of that gap (4 frames, moving 2 px more a step to
keep the speed) instead of a 2-frame beat that lands 2 or 3 frames apart.

**Why:** the frame check runs once per redraw. A redraw longer than a frame puts the next check two frames later, on
the same parity, so an animation tied to the other parity never runs. And a step that lands 2 or 3 frames apart reads
as stutter even when the average speed is right; an even slower beat looks smooth.

**Mistake it prevents:** a pulse at half its rate and a turning wireframe that stopped, with nothing wrong in either
animation's code; a marquee that jitters (or "ghosts") because it caught up by 2 or 3 pixels a step.

### Move work that doesn't need the UI lock to the other core

If the UI task and the main loop share one core (as they should, to keep core 0 for the panel's refill), work that
only computes (a frame of an animation worked out ahead, a decode) can run on a low-priority task on core 0 while the
last result shows. The task writes only its own output buffers; the UI task uses them once the task is idle. Check the
panel's lost-refill counter while it runs.

**Why:** a step that costs 20–30 ms of CPU fits in no frame on the UI core next to the redraws, but costs nothing there
if it is ready when needed.

**Mistake it prevents:** halving an animation's speed to make room for its own computation.

### Spread work across frames, and split big redraws into pieces drawn off screen

Plan which frame each periodic update draws in, so that no refresh carries several of them at once: offset two
animations by a few frames, and let a once-a-second update wait for a frame without an animation step. Split any
redraw that takes longer than a few milliseconds into pieces sized by their measured cost, one piece a frame, never in
a frame that already carries a step. When the pieces would show half done, draw them into spare buffers and swap the
result in at once.

**Why:** a refresh that carries a step plus a clock update plus a scroll can take longer than a frame, and the step in
it is then late. Small pieces keep every refresh short.

**Mistake it prevents:** a hitch once a second when the clock and an animation coincide, or a visible half-drawn state
while a large part redraws.

### Pre-draw what does not change, and copy it per step

Draw expensive content once into an image and let each animation step copy or move that image: rotation frames of a
spinning part, a line of text drawn once into a strip that a marquee step shows at a new offset, a screen drawn once
for a slide transition, a scrolling page of many parts drawn once into one image. Fill hundreds of tiny shapes into one
buffer and draw it as one image instead of issuing one draw call each. Make sure an opaque image tells LVGL it covers
what is under it, or LVGL draws everything underneath too. Build pre-drawn images from the real state when a page
opens, never from a default that is corrected a moment later.

**Why:** copying ready pixels is far cheaper than drawing rings, glyphs or many small rectangles, and each LVGL draw
call carries its own overhead. LVGL 9.2's `lv_image` never reports that it covers its area.

**Mistake it prevents:** a slide or scroll that redraws both screens every step, a chart of tiny cells that takes a
fifth of a second to draw, and pre-drawn parts visibly changing size a second after a page opens.

### Bake expensive effects into an image once, not into every frame

A gradient fade over a photo, a blur, soft rounded corners or a translucent full-screen layer cost per pixel every
time LVGL draws them. Compute such effects once, when the content changes, into a copy of the image (or into small
images of their own, for corners), and show the result as a plain opaque image. When a full-screen fade animates over
a still screen, keep the changing pixels as a list and write the mixed colours into them each step, invalidating only
their areas, instead of drawing a translucent image over everything. Budget the memory the baked copy costs and free
it when the page hides.

**Why:** an effect computed once costs milliseconds once; drawn by LVGL it costs on every refresh that touches the
area, which on a full-screen image is every refresh.

**Mistake it prevents:** fade steps that run 25 ms late because each one blends a translucent full-screen image.

### Blend in your own code on an RGB565 panel, with ordered dithering

RGB565 has only 32 or 64 levels per channel, so soft gradients show bands, and rounding matters. Do gradients, fades
and blurs in your own integer code at more precision than the panel has, then dither onto the RGB565 levels with a
small ordered (Bayer) matrix. Do not rely on LVGL to blend a gentle gradient over an image: its RGB565 blending
rounds down. Always mix from the original colours, never by blending a pixel that was already rounded.

**Why:** rounding down means that even a 1 % blend darkens a light pixel by a whole level, so the top of a fade shows
as a hard line where the blend starts. Repeated in-place blending loses small steps to rounding, so parts of a
gradient lag and then jump.

**Mistake it prevents:** a visible line at the top of every fade, banding in blurred gradients, and a transition whose
end shows as a line.

### Run a transition as a function of its two images and one front

For a sweep or cross-fade from one image to another, keep both images unchanged and compute each shown row afresh
from them for the transition's current position (its front), with a soft edge. On each frame, rewrite every row whose
mix changed at that one front, all of them, and ease the front's movement in and out. Let a slow frame simply move the
front further. When the front passes the end, the shown image must equal the target exactly.

**Why:** rows mixed from earlier, already rounded rows drift; rows written at different fronts (in stripes over
several frames) blend against each other and make bands. A pure function of the two images and one front is always
right, however late a row is written.

**Mistake it prevents:** a sweep that shows lines, stripes or a blend running backwards between bands, after several
rounds of patching the stripes.

### Measure frame timing on the device with counters built into the firmware

Build counters into the display code: refreshes a second, each refresh's start within its frame, its draw time and
its wait; animation steps drawn a frame or more late, sorted by why; whole-screen redraws with the caller; and lost or
late panel frames (frame ends that came off the panel's period). For a screen with several animations, count each
animation's panel frames between steps as a histogram and log it once when the screen closes: an average rate hides
stutter, the histogram shows it. Log the periodic counters only while a tool asks for them (see
[serial-and-debugging.md](serial-and-debugging.md): their own lines can stall the drawing). Measure where the time goes
before changing animation logic, and change one thing at a time against the same scenario. Remember that two counters
can measure different things: a step counts from its check, a refresh from when it could draw.

**Why:** a stutter looks the same whatever causes it. Only numbers per refresh and per cause tell a slow draw from a
held lock, a full redraw or a lost refill.

**Mistake it prevents:** fixing the wrong layer, and trusting a counter that cannot see the problem (a late-refresh
count that missed steps waiting before the refresh).

### Price screen rotation before you offer it

An RGB panel always scans the same way, and when LVGL draws straight into the framebuffers the driver's swap and
mirror settings cannot turn the picture. Rotation then means LVGL draws into one more full frame and every changed
area is copied, turned, into the framebuffer, on top of the normal drawing. Allocate the extra frame only when a
rotation is chosen, measure the first full redraw after each change, and design animations to cope with fewer steps a
second when turned. For animations that change scattered pixels, write those pixels straight into the framebuffers in
their turned order instead of letting LVGL redraw and turn their area.

**Why:** the turned copy is PSRAM-bound work added to the draw for every changed pixel; what is smooth unturned can
miss most of its frames turned.

**Mistake it prevents:** a rotation setting that quietly halves the frame rate of the busiest screens.

Here: the board allocates the extra frame on the first turn and logs `rotation N: full redraw X ms (turning Y ms)`
(`docs/HARDWARE.md`, rotation); the setting is Settings → SCREEN → Screen rotation (`docs/features/display.md`).
