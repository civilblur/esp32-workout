# Music

The MUSIC tab and the session screen's media bar. Terms: GLOSSARY "Media bar", "Media player", "Triggers row",
"Trigger tap". The trigger buttons themselves: `triggers.md`.

## What it does

- MUSIC: playing or paused, the song and artist, previous, play/pause and next, the track times, and the volume (a tap
  or a drag; sent as the finger lifts). The ring of ticks round play/pause is the track position.
- The media bar: previous, play/pause (a plain ring shows the position), next, the song and artist, and at its end
  the WORKOUT MUSIC button (the trigger button marked workout music; none marked, no button).
- Both are shells over the media port. On the device the port is Home Assistant's media player
  (`home_assistant::HaMediaSource`, the player from the `ha_settings` record, chosen in Settings → HOME ASSISTANT →
  `Media player`): without a player the controls are off, without times or a volume number, and the song's place says
  why (`home_assistant::to_media_off`): no player chosen `Music controls come with Home Assistant`; logged out `Log in
  to Home Assistant first`; unreachable `Can't reach Home Assistant` (warn); connecting `Connecting`; connected but
  the player not reported or unavailable `Unavailable`. A safe start has no player (`media::NoMediaSource`).
- Next on an idle or off player sends play first, and next once it plays (esp32-music-display's play-before-next).
- The position moves each second while playing: the last report plus the time since, never past the duration.
  Unreachable keeps the last report for the reconnect; logged out forgets it.
- A media command Home Assistant refuses changes nothing and says nothing: the page shows what the player reports.
- A player without previous (`MediaState::can_previous`): the button hidden, its place kept so the ring stays put. A
  Volume control without volume_set (`can_set_volume`): the volume bar is a readout (lit up to the level in dim, no
  touch; R45), the value dim.
- The volume bar (owner 2026-12-30, esp32-music-display's control vs level): it shows the Volume level's level
  (`ha_settings.media_volume_level`, else the Volume control's, else the media player's); a slide sends
  `media_player.volume_set` to the Volume control. Whether the level follows is not the board's concern: the bar shows
  the level's next report, never the slid value as a guess.
- MUSIC's TRIGGERS row: the trigger buttons in their order (none: no section), the workout music one with the music
  glyph, the others the bolt; two share the row, three or more are 168 px each and the row scrolls sideways. A tap
  runs it (`trigger::TriggerService::run`) and shows only what Home Assistant answers: held with `Sending…`, then a
  check and `Done` for 2 s or the warning glyph and why for 4 s (`Can't reach Home Assistant` not connected or the
  socket dropped, `Home Assistant didn't answer` connected but no answer in 10 s (`shared::Error::timed_out`), `Home
  Assistant couldn't run it`, all warn; `Log in to Home Assistant first` dim), the words right after the TRIGGERS
  label. Each button sends on its own (a held one takes no second tap); the line says the latest tap's words. With
  Home Assistant not connected the buttons are dim and a tap fails at once with why (nothing sent). The media bar's
  WORKOUT MUSIC button does the same, its words in the song's two lines (the label, then the outcome); auto workout
  music's run at a session's first set shows there the same way (R44).

## CJK in the song's words

Owner 2026-12-29: "the music metadata needs to support displaying CJK too, right now it just shows rectangular
blocks". The title and artist on MUSIC and in the media bar draw Chinese, Japanese and Korean with the CJK fallback
(GLOSSARY; `ui_kit/cjk_font.h`, the type rule in DESIGN-LANGUAGE "Type scale and spacing"); the labels call
`ui_kit::use_cjk_fallback`. Every other text is unchanged.

- Glyphs: GNU Unifont 18.0.01 (SIL OFL 1.1, `firmware/assets/fonts/Unifont-OFL.txt`; pinned in
  `firmware/tools/font_deps.txt`), cut by `firmware/tools/make_cjk_font.py`: Han of GB 2312, JIS X 0208 (cp932) and
  Big5 level 1 (10 522 of 20 992), all 11 172 Hangul syllables, kana and CJK punctuation, Hangul jamo, enclosed CJK,
  CJK compatibility ideographs, full- and halfwidth forms, symbols and dingbats (U+25A0–U+27BF, U+2B00–U+2BFF), U+FFFD;
  23 934 glyphs.
- What a character with no glyph shows: an emoji (U+1F000–U+1FAFF, flag tags) nothing; any other (rare Han such as
  堃, anything beyond the first plane such as 𠮷) U+FFFD, drawn as a dotted square in a full-width cell. Before the
  table is read, or when it can't be, LVGL's box.
- Which table: the header carries a table id (the first four bytes of the SHA-256 of the rest), and the firmware is
  built with the id of the committed table (`ui_kit/cjk_table_id.h`, written by the generator with it). At start a
  missing partition, a broken or short table, or another table's id leaves the fallback off with a warning in the log
  (`cjk font: not started, …`), so no wrong glyph is ever drawn. Only `idf.py flash` writes `fonts`: `idf.py app-flash`,
  and updates over Wi-Fi when they come (they write an app slot only), leave the old table, so a firmware with a new
  table needs a USB flash of `fonts` too, or the update must write it.
- Flash: the table is 765 600 bytes in the 786 432-byte `fonts` partition (20 832 spare; the old empty `art`, same
  offset and size), never in the app image. Big5 level 2 (about 190 KB) does not fit.
- Memory: the index (7 576 bytes) and a 128-glyph cache (4 608 bytes) in PSRAM (`lv_malloc`), 12 184 bytes in all;
  nothing kept in internal RAM but a few hundred bytes of static state. The index is read in 1 KB pieces at start (the
  flash driver bounces a read into PSRAM through an internal buffer as big as the read); a glyph is read (32 bytes)
  the first time it is drawn after leaving the cache.
- Known limits (code review 2026-12-30): a glyph not in the cache is read from flash inside the LVGL task, so while
  the journal or the event log erases a sector (no flash auto suspend) that draw waits, typically about 45 ms; no data
  is lost and nothing locks up.
- Known limits: decomposed text shows a dotted square per part, except the kana voicing marks: conjoining Hangul jamo
  (U+1100–U+11FF, Korean from macOS file names) and Latin combining accents (U+0300–U+036F) are not composed. Before
  the fallback these showed LVGL's box.
- Measured in the device build (2026-12-30): about 240 bytes of static internal RAM (the two twin fonts, the state),
  about 4 KB of code; the app image 3 119 984 bytes, 40 % of its 5 MB slot free. Not yet measured on the board: the
  lowest internal free at start (112 KB before; the change keeps nothing else in internal RAM, so it stays above the
  100 KB floor).

## Files

`firmware/components/media/` (`port/media_source.h`, `ui/`), `app/src/ui/music_controller.{h,cpp}`,
`app/src/ui/media_slot_hold.h`, `app/include/app/ui/trigger_taps.h`, `trigger/ui/trigger_views.h` (the tap's words),
`ui_kit` (play ring, skip buttons, level bars, volume bar, trigger buttons),
`demo/demo_media_source.h`, `home_assistant/service/ha_media_source.h`, `ui_kit/cjk_font.h` (CJK). Host tests: `tests/host/media/`,
`tests/host/ui_kit/glyph_table_test.cpp`, `glyph_scale_test.cpp`,
`tests/host/demo/demo_media_source_test.cpp`, `tests/host/home_assistant/ha_media_source_test.cpp`.

## Rules

- `MediaSource::on_changed` is one slot: the screen on show takes it and gives it back. A change updates the screen in
  place. `HaMediaSource` calls it only when something shown changed (not for the position alone); `on_position` (one
  slot too, held with on_changed by `MediaSlotHold`) tells a position that moved alone: each second while playing,
  and a seek; MUSIC then moves only its ring and time, the media bar its ring.
- `MediaState::can_previous` and `can_set_volume` say what the player takes (Home Assistant's `supported_features`).
- The media slice knows no Home Assistant and no trigger: the app hands it the trigger buttons' views
  (`media::ui::TriggersView`, `BarTriggersView`: the session's media bar shows up to 3 trigger glyphs, the workout
  music one first, owner 2026-12-29; a failed tap's words take both song lines, wrapped) and why there is no player (`media::ui::MediaOff`).
- Home Assistant's status reaches `HaMediaSource::set_status` through `AppPorts::on_ha_status` (the app owns
  `HaService::on_status_changed`).
- MUSIC's song title is upper case, as every `title`; the artist and the media bar's words are as given (`body`). All
  end in "…" when too long.
- No call on the port blocks the main loop.

## Sim scenarios

`music`, `music.paused`, `music.unavailable`, `session.media`, `session.media_unavailable`; plan 6c's in
`sim/scenarios/sim_scenarios_triggers.cpp`: `music.triggers*`, `music.ha_player`, `music.no_previous`,
`music.fixed_volume`, `session.media.workout_music*`, `session.media.auto_workout_music`,
`session.media.auto_workout_music_unreachable`. CJK: `music.cjk_{zh,ja,ko,mixed,missing,long}` and
`session.media_cjk_{zh,ja,ko,mixed,missing,long}` (every character drawn, U+FFFD only in `missing`, an emoji
nothing, a long line cut with "…").
