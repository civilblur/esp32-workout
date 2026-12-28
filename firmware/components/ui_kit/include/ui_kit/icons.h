#pragma once
// The icons: Material Symbols Rounded glyphs (Apache 2.0, google/material-design-icons, pinned in
// tools/font_deps.txt; outline: FILL 0, weight 300, optical size 20), drawn as text in an icon type token (kTypeIcon, kTypeIconTab,
// kTypeIconSmall). Each constant is the glyph's UTF-8 string. Only these glyphs are in the icon fonts:
// tools/make_fonts.sh reads this file (each line's \u code point and the Material Symbols name that starts its
// comment) and checks every name against the font's own codepoints list.
//
// The Wi-Fi lock and the signal fan are drawn, not glyphs (ui_kit/src/ui/wifi_icons.cpp).
namespace ui_kit {

// The tab bar's five tabs (app_shell/model/app_tabs.h).
inline constexpr const char* kIconHome = "\uE9B2";         // home: the HOME tab
inline constexpr const char* kIconRoutines = "\uE26C";     // notes: the ROUTINES tab
inline constexpr const char* kIconStats = "\uE26B";        // bar_chart: the STATS tab
inline constexpr const char* kIconMusic = "\uE405";        // music_note: the MUSIC tab
inline constexpr const char* kIconSettings = "\uE429";     // tune: the SETTINGS tab
// Lists, notices, setup.
inline constexpr const char* kIconChevronLeft = "\uE5CB";  // chevron_left: the header's back chevron
inline constexpr const char* kIconChevronRight = "\uE5CC"; // chevron_right: a list row's chevron
inline constexpr const char* kIconClose = "\uE5CD";        // close
inline constexpr const char* kIconWifi = "\uE63E";         // wifi
inline constexpr const char* kIconWifiOff = "\uE648";      // wifi_off: no Wi-Fi
inline constexpr const char* kIconError = "\uF8B6";        // error: something did not work
inline constexpr const char* kIconCheck = "\uE668";        // check: it worked (setup done, Wi-Fi connected)
inline constexpr const char* kIconAdd = "\uE145";          // add: add one to a list
// Steppers, the split button.
inline constexpr const char* kIconRemove = "\uE15B";       // remove: a stepper's minus
inline constexpr const char* kIconExpandLess = "\uE5CE";   // expand_less: the split button's closed menu
inline constexpr const char* kIconExpandMore = "\uE5CF";   // expand_more: the same, open
// The session screen.
inline constexpr const char* kIconDumbbell = "\uEB43";     // fitness_center: WEIGHT's dumbbell
inline constexpr const char* kIconHowTo = "\uE873";        // description: the how-to button
inline constexpr const char* kIconUndo = "\uE166";         // undo: the menu's UNDO
// MUSIC and the media bar.
inline constexpr const char* kIconPlayArrow = "\uE037";     // play_arrow: play
inline constexpr const char* kIconPause = "\uE034";         // pause
inline constexpr const char* kIconSkipPrevious = "\uE045";  // skip_previous: the previous track
inline constexpr const char* kIconSkipNext = "\uE044";      // skip_next: the next track
// The trigger buttons (MUSIC's TRIGGERS, the media bar's WORKOUT MUSIC).
inline constexpr const char* kIconQueueMusic = "\uE03D";    // queue_music: the workout music button
inline constexpr const char* kIconBolt = "\uEA0B";          // bolt: every other trigger button
inline constexpr const char* kIconWarning = "\uF083";       // warning: a trigger tap that failed
// The routine editor.
inline constexpr const char* kIconDragHandle = "\uE945";   // drag_indicator: a row's drag handle in REORDER mode
inline constexpr const char* kIconSwapVert = "\uE8D5";     // swap_vert: REORDER
inline constexpr const char* kIconVariantBlock = "\uEA04"; // arrow_split: the variant block's row (B1 or B2 goes here)
// The keyboard's keys.
inline constexpr const char* kIconShift = "\uE5F2";        // shift: the shift key
inline constexpr const char* kIconBackspace = "\uE14A";    // backspace: the delete key

}  // namespace ui_kit
