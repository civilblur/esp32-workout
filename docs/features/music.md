# Music

The MUSIC tab and the session screen's media bar. Terms: GLOSSARY "Media bar", "Media player".

## What it does

- MUSIC: playing or paused, the song and artist, previous, play/pause and next, the track times, and the volume (a tap
  or a drag; sent as the finger lifts). The ring of ticks round play/pause is the track position.
- The media bar: previous, play/pause (a plain ring shows the position), next, the song and artist.
- Both are shells over the media port. On the device the port is Home Assistant's media player
  (`home_assistant::HaMediaSource`, the player from the `ha_settings` record, read at the start until the Music player
  page comes): with no player chosen, Home Assistant not connected or the entity unavailable the controls are off and
  say so, without times or a volume number. A safe start has no player (`media::NoMediaSource`). TRIGGERS and the
  workout-music button come with plan 6c.

## Files

`firmware/components/media/` (`port/media_source.h`, `ui/`), `app/src/ui/music_controller.{h,cpp}`,
`app/src/ui/media_slot_hold.h`, `ui_kit` (play ring, skip buttons, level bars, volume bar),
`demo/demo_media_source.h`, `home_assistant/service/ha_media_source.h`. Host tests: `tests/host/media/`,
`tests/host/demo/demo_media_source_test.cpp`, `tests/host/home_assistant/ha_media_source_test.cpp`.

## Rules

- `MediaSource::on_changed` is one slot: the screen on show takes it and gives it back. A change updates the screen in
  place. `HaMediaSource` calls it only when something shown changed (not for the position alone); `on_position` (one
  slot too) tells a position that moved alone: each second while playing, and a seek. The screens bind it in 6c-5b.
- `MediaState::can_previous` and `can_set_volume` say what the player takes (Home Assistant's `supported_features`);
  the screens use them in 6c-5b.
- Home Assistant's status reaches `HaMediaSource::set_status` through `AppPorts::on_ha_status` (the app owns
  `HaService::on_status_changed`).
- MUSIC's song title is upper case, as every `title`; the artist and the media bar's words are as given (`body`). All
  end in "…" when too long.
- No call on the port blocks the main loop.

## Sim scenarios

`music`, `music.paused`, `music.unavailable`, `session.media`, `session.media_unavailable`.
