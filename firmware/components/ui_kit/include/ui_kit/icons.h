#pragma once
// The icons: Material Symbols Rounded glyphs (Apache 2.0, google/material-design-icons, pinned in
// tools/font_deps.txt; filled, weight 500), drawn as text in an icon type token (kTypeIcon, kTypeIconTab,
// kTypeIconLarge). Each constant is the glyph's UTF-8 string. Only these glyphs are in the icon fonts:
// tools/make_fonts.sh reads this file (each line's \u code point and the Material Symbols name that starts its
// comment) and checks every name against the font's own codepoints list.
//
// The Wi-Fi lock and the signal fan are drawn, not glyphs (ui_kit/src/ui/wifi_icons.cpp), and so is the back chevron.
namespace ui_kit {

// The tab bar's five tabs (app_shell/model/app_tabs.h).
inline constexpr const char* kIconHome = "\uE9B2";         // home: the HOME tab
inline constexpr const char* kIconRoutines = "\uE241";     // format_list_bulleted: the ROUTINES tab
inline constexpr const char* kIconStats = "\uE26B";        // bar_chart: the STATS tab
inline constexpr const char* kIconMusic = "\uE405";        // music_note: the MUSIC tab
inline constexpr const char* kIconSettings = "\uE429";     // tune: the SETTINGS tab
// Lists, notices, setup.
inline constexpr const char* kIconChevron = "\uE5CC";      // chevron_right
inline constexpr const char* kIconClose = "\uE5CD";        // close
inline constexpr const char* kIconWifi = "\uE63E";         // wifi
inline constexpr const char* kIconWifiOff = "\uE648";      // wifi_off: no Wi-Fi
inline constexpr const char* kIconError = "\uF8B6";        // error: something did not work (a wrong password, a join that failed, the safe start)
inline constexpr const char* kIconCheck = "\uE668";        // check: it worked (setup done, Wi-Fi connected)
inline constexpr const char* kIconAdd = "\uE145";          // add: add one to a list

}  // namespace ui_kit
