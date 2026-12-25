# Music

The MUSIC tab and the session screen's media bar. Terms: GLOSSARY "Media bar", "Media player".

## What it does

- MUSIC: playing or paused, the song and artist, previous, play/pause and next, the track times, and the volume (a tap
  or a drag; sent as the finger lifts). The ring of ticks round play/pause is the track position.
- The media bar: previous, play/pause (a plain ring shows the position), next, the song and artist.
- Both are shells over the media port. On the device there is no player until Home Assistant is connected (plan 6), so
  the controls are off and say so. TRIGGERS and the workout-music button come with it.

## Files

`firmware/components/media/` (`port/media_source.h`, `ui/`), `app/src/ui/music_controller.{h,cpp}`,
`app/src/ui/media_slot_hold.h`, `ui_kit` (play ring, skip buttons, level bars, volume bar),
`demo/demo_media_source.h`. Host tests: `tests/host/media/`, `tests/host/demo/demo_media_source_test.cpp`.

## Rules

- `MediaSource::on_changed` is one slot: the screen on show takes it and gives it back. A change updates the screen in
  place.
- Song and artist are shown as given, never upper-cased, and end in "…" when too long.
- No call on the port blocks the main loop.

## Sim scenarios

`music`, `music.paused`, `music.unavailable`, `session.media`, `session.media_unavailable`.
