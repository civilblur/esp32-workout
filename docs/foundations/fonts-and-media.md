# Fonts and media

How to get text, icons and downloaded images onto an ESP32-S3 screen: fonts generated from sources and checked for
every character the UI uses, crisp pixel fonts, a fallback that covers whatever text a server sends (CJK included),
icons as generated assets, and images decoded from the network under a tight memory budget. Text from outside and
images from outside have the same problem: the firmware cannot know in advance what will arrive, so coverage and
sizes must be planned for the worst case. Where buffers belong and how to cap them is in [memory.md](memory.md);
where large tables live in flash is in [flash-and-crashes.md](flash-and-crashes.md); caching and spooling to the card
are in [storage.md](storage.md).

## Rules

### Generate fonts and icons with a script, pin the converter, commit the output

Keep the font and icon sources in the repository and generate the LVGL files with one script per kind, with the
converter's version pinned and installed locally rather than globally. Commit the generated files, so a normal build
needs no converter, and run the script only when a source, size or range changes. Put every size, range and fallback
in the script, not in hand-edited output.

**Why:** generated fonts and icons are code the build depends on. A converter that changes version, or output edited
by hand, makes the next regeneration silently different.

**Mistake it prevents:** a font regenerated months later with another converter version that maps glyphs differently,
or a size nobody can reproduce.

### Check glyph coverage in the smoke check

Add a check that reads the generated fonts the way LVGL reads them and fails on two things: a code point that maps to
another code point's glyph, and a character in any UI string literal that no font in its fallback chain has. Run it
with the other quick checks before every commit.

**Why:** a missing glyph is invisible until that exact text shows on the device. Worse, a font converter can emit a
compact character map in which a missing character points at a neighbour's glyph, so the screen draws a wrong
character instead of a box, and nobody notices until a reader does.

**Mistake it prevents:** a Japanese warning tag drawn with the wrong kanji, and new UI copy that shows boxes on the
device.

### Use pixel fonts at whole multiples of their native size

A pixel font is designed on a grid. Generate it at 1 bit per pixel without anti-aliasing, at its native size and at
whole multiples of it, so every stroke stays the same width. A size between multiples gives strokes of two different
widths; use one only where a size in between is truly needed, and check it on the screen. Scale a fallback bitmap font
by whole or half steps for the same reason, and pick per size the step nearest to the main font's letter height.

**Why:** at whole multiples each source pixel becomes an equal block. At 2.5× some pixels become 2 wide and some 3,
which shows as uneven, wobbly letters on a sharp LCD.

**Mistake it prevents:** text that looks blurred or uneven at some sizes, discovered only after the layout was built
around those sizes.

### Generate large sizes with only the characters they show

A big clock or a headline font at several times the native size costs flash, and RAM too when read-only data is
copied into PSRAM. Generate such sizes with only the characters they display (digits and a colon, a handful of
capitals, plain ASCII), and let anything else fall back to a smaller font.

**Why:** a glyph's bitmap grows with the square of its size. A full Latin range at 10× is many times the cost of the
dozen characters a clock needs.

**Mistake it prevents:** hundreds of kilobytes of glyphs that are never drawn, in an image that has no room to spare.

### Give every font a fallback that covers whatever text can arrive

Text from a server (song titles, names, task titles) can contain any character, and no check at build time can see
it. Chain every UI font to a fallback that covers at least Unicode's first plane: CJK, kana, Hangul, symbols and other
scripts. Make default-ignorable characters (zero-width space and joiners, variation selectors) draw nothing, and draw
combining marks over the character before them. Size each font's line height so the fallback's cell fits inside it,
or tall glyphs are clipped. Accept a placeholder box for what lies outside the first plane (emoji), and say so in the
spec.

**Why:** a missing glyph in outside text cannot be fixed at build time. A complete fallback turns an unknown string
into readable text instead of boxes, and handling the invisible characters stops them from drawing as dashed boxes.

**Mistake it prevents:** a Korean or Japanese title shown as a row of boxes, a heart emoji followed by a stray box for
its variation selector, or CJK glyphs cut off at the top of a small font's line.

### Read a large fallback table from flash, a glyph at a time, through a small cache

A first-plane bitmap font is over a megabyte. Keep its glyphs in a data partition, keep only a compact index of runs
(consecutive code points of the same width) in memory, read a glyph's bitmap when it is first drawn, and keep recent
glyphs in a small cache keyed by code point. Scale the bitmap into LVGL's glyph buffer when drawing. The task that
draws then reads flash, so its stack must be in internal RAM (see [memory.md](memory.md)).

**Why:** a page of text uses a few dozen distinct glyphs, so a cache of a hundred or so serves nearly every draw. The
index is a few kilobytes; the whole table in memory would be a megabyte or more.

**Mistake it prevents:** a fallback font that takes so much PSRAM that downloaded images can no longer be decoded.

### Make icons from vector sources as alpha-only images, recoloured when drawn

Draw each icon once as a vector source on a fixed grid, and generate alpha-only images (LVGL's A8) at each size the UI
uses, with whole-number scale steps. Colour them at runtime (`image_recolor`), so one image serves every colour and
state. When a family of icons must follow strict drawing rules (line widths, openings, outlines), write those rules
down with a measured reference, and draw such icons from code to the rules rather than from bitmaps.

**Why:** an alpha-only image is half or a quarter of a coloured one and needs no copy per colour. Sizes generated from
one source stay consistent; sizes scaled at runtime blur.

**Mistake it prevents:** a set of icons in slightly different weights and colours, and a new state that needs a new
image file.

### Know which image kinds your decoders handle, and decode at the smallest scale that still covers

Check what the images you will receive actually are before choosing a decoder. JPEG comes as baseline and as
progressive: a small streaming decoder (TJpgDec, which is in the ESP32-S3's ROM) reads only baseline, and a progressive
file needs a decoder that holds coefficients for the whole image. PNG may be interlaced. Read the header first to tell
the kinds apart and to get the size. For JPEG, use the decoder's own downscaling (1/2, 1/4, 1/8) and pick the smallest
output that still covers the target, so the full-size image never exists in memory.

**Why:** music servers and other sources hand out full-size originals of every kind. A decoder chosen for the first
test file fails on a large share of real ones.

**Mistake it prevents:** covers that never show because they are progressive, or a decode that needs megabytes
because it produced the full size first.

### Cover-crop first, then shrink by area average

Fill a square or fixed frame by cropping the source's centre to the target's aspect ratio (CSS `object-fit: cover`),
then shrink the crop to the target by area averaging: each target pixel is the mean of every decoded pixel it covers,
split where a pixel straddles two. Do it row by row as the decoder delivers rows, so only the finished image and a
couple of rows of sums are held. Grow a smaller source with bilinear filtering. Refuse a crop so large that one target
pixel would cover an absurd number of source pixels.

**Why:** keeping every Nth pixel aliases, and dropping to a coarser decode scale then growing the result back blurs.
An area average uses every decoded pixel and stays sharp.

**Mistake it prevents:** covers that look blurry or shimmer with aliasing although the source was sharp.

### Decode large images in strips under a PSRAM budget, and lose quality in steps you choose

Before decoding, work out the budget: free PSRAM less what must stay available (the images already held and a
spare). When a decode at the sharp scale does not fit in one pass, decode the crop in horizontal strips at that scale
into the same shrinker, re-reading the source for each strip, with the fewest strips that fit. Only when no strip count
fits, step down to a coarser scale, and below that to cheaper approximations, in an order you have chosen and tested.
Mark a result made below its sharp scale as reduced, so it is not cached as final and can be decoded again when memory
allows.

**Why:** PSRAM is short at exactly the moments a new image arrives. Strips trade time for memory without losing
sharpness; an unplanned fallback gives a blurry result that then sticks.

**Mistake it prevents:** a large cover decoded at a quarter scale and blurry, while the same scale in strips would have
been sharp.

### Show a preview while a large image downloads

When a large image will take seconds to download and decode, show a cheap approximation as soon as the data allows,
then replace it with the sharp result. A progressive JPEG's first scan holds one value per 8 × 8 block, enough for a
tiny image; a baseline JPEG can be decoded at 1/8 as it streams in. Blur the approximation on purpose, so it reads as
soft colour, not as blocks, and dither it. Take the image's colours from the preview and keep them for the sharp image,
so nothing else on screen changes colour when it lands. Never cache a preview.

**Why:** a soft version of the new image says at once that the track changed; the old image or a placeholder held for
several seconds looks broken.

**Mistake it prevents:** the previous cover held through a long download, or a blocky low-resolution image grown to
full size.

### Cache the finished image, not the source

Store what you show: the cropped, shrunk image at the screen's size, re-encoded once (a high-quality JPEG is small and
fast to decode), with any metadata you need in the file itself. Reading it back is then one small decode, with none of
the original's size, kind or memory problems. Put a format version in the cache key (see [storage.md](storage.md)).

**Why:** the original may be megabytes, progressive and slow; the finished image is a fixed, known size and kind.

**Mistake it prevents:** every track change paying the full download and decode again, or a cache whose entries are as
hard to decode as the network files.

### Never trust sizes from outside, and tell "never" from "not now"

Read an image's dimensions and kind from its header before allocating anything, and compute the decode's memory from
them. Cap the bytes read from the network, since a stream can be endless. Classify each failure: a format the decoder
cannot read will fail the same way every time, so mark it and never fetch it again; lack of memory, a cut download or a
network error may pass, so retry those with backoff. Every allocation sized by the file goes through the room check in
[memory.md](memory.md).

**Why:** headers can claim any size, and a file that can never be decoded otherwise costs a download and a decode on
every retry, forever.

**Mistake it prevents:** an abort on a huge header, or a board that keeps downloading the same unsupported file.
