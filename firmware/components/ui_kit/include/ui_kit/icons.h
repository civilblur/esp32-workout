#pragma once
// The icons: Material Symbols Rounded glyphs (Apache 2.0, google/material-design-icons, pinned in
// tools/font_deps.txt; filled, weight 500), drawn as text in an icon type token (kTypeIcon, kTypeIconTab,
// kTypeIconLarge). Each constant is the glyph's UTF-8 string. Only these glyphs are in the icon fonts:
// tools/make_fonts.sh reads this file (each line's \u code point and the Material Symbols name that starts its
// comment) and checks every name against the font's own codepoints list.
//
// One picture per meaning (GLOSSARY "Walking figure", "Trip strip"): the walking figure is a walk time, as in a maps
// app ("[walk] 4": a 4 min walk to the stop; owner 2026-12-03, walking figure = walk time), never beside a countdown;
// the chevron between two line badges is a transfer.
namespace ui_kit {

// Glance screens.
inline constexpr const char* kIconWalk = "\uE536";          // directions_walk: a walk time
inline constexpr const char* kIconChevron = "\uE5CC";       // chevron_right: a transfer in a trip strip (a row's disclosure is a drawn line)
inline constexpr const char* kIconClose = "\uE5CD";         // close: a search field's clear button
// Vehicle types (GLOSSARY "Vehicle type").
// The metro: not a glyph but the T mark (the tunnelbana sign of the line chips, make_t_mark). icon(), and every helper
// that draws through it (add_row_icon, make_chip, the nav bar's title icon), draws the T mark in its place, sized to
// the icon's ink (owner 2026-12-13: the tunnel glyph is gone everywhere; the metro is always the T mark).
inline constexpr const char* kIconMetro = "T";
// Whether glyph is kIconMetro (compared by its text, so a copy of the pointer anywhere still says so).
constexpr bool is_metro_icon(const char* glyph) { return glyph != nullptr && glyph[0] == 'T' && glyph[1] == '\0'; }
inline constexpr const char* kIconBus = "\uEFF6";           // directions_bus
inline constexpr const char* kIconCommuterTrain = "\uE570"; // train
inline constexpr const char* kIconLocalTrain = "\uEFF8";    // directions_railway
inline constexpr const char* kIconTram = "\uE571";          // tram
inline constexpr const char* kIconBoat = "\uEFF5";          // directions_boat
// Notices: one icon per cause.
inline constexpr const char* kIconWarning = "\uE86B";       // change_history: a solid triangle; the icon() draws a dark "!" on it (the warning)
inline constexpr const char* kIconWifiOff = "\uE648";       // wifi_off: no Wi-Fi
inline constexpr const char* kIconError = "\uF8B6";        // error: something did not work (a wrong password, a join that failed, the safe start)
inline constexpr const char* kIconCloudOff = "\uE2C1";      // cloud_off: SL not answering
inline constexpr const char* kIconClock = "\uEFD6";         // schedule: the clock is not set yet ("Väntar på klockan"), and the Tidtabell tab
inline constexpr const char* kIconEventBusy = "\uE615";     // event_busy: no departures for days
inline constexpr const char* kIconDayOff = "\uE16B";        // weekend: a day off
inline constexpr const char* kIconPause = "\uE1A2";         // pause_circle: paused
// The tab bar's five tabs (app_shell/model/app_tabs.h).
inline constexpr const char* kIconHome = "\uE9B2";         // home: the HOME tab
inline constexpr const char* kIconRoutines = "\uE241";     // format_list_bulleted: the ROUTINES tab
inline constexpr const char* kIconStats = "\uE26B";        // bar_chart: the STATS tab
inline constexpr const char* kIconMusic = "\uE405";        // music_note: the MUSIC tab
inline constexpr const char* kIconSettings = "\uE429";     // tune: the SETTINGS tab (the same glyph as kIconVehicleTypes)
inline constexpr const char* kIconTransit = "\uF36B";       // bus_railway: a stop whose vehicle type is not known (the stop search)
// The Resväg tab, the settings row "Resvägar" and the Resväg empty state: the plain train front, unframed (owner
// 2026-12-10: the framed `subway` shrinks the vehicle; the icon must read clearly). The same glyph as
// kIconCommuterTrain (already in the fonts).
inline constexpr const char* kIconTrainFront = kIconCommuterTrain;
inline constexpr const char* kIconGear = "\uE8B8";          // settings: the settings tab
// Settings and setup.
inline constexpr const char* kIconCheck = "\uE668";         // check: it worked (setup done, Wi-Fi connected)
inline constexpr const char* kIconSelect = "\uE836";        // radio_button_unchecked: a row that can be ticked (iOS multi-select)
inline constexpr const char* kIconSelected = "\uF0BE";      // check_circle: that row ticked
inline constexpr const char* kIconVehicleTypes = "\uE429";  // tune: the settings row "Färdmedel" (not a vehicle: the
                                                             // row "Resvägar" above it is the train front)
inline constexpr const char* kIconCalendar = "\uEBCC";      // calendar_month: the weekly schedule
inline constexpr const char* kIconLanguage = "\uEA07";      // language
inline constexpr const char* kIconWifi = "\uE63E";          // wifi
inline constexpr const char* kIconDisplay = "\uE3AB";       // brightness_6: display
inline constexpr const char* kIconLightMode = "\uE518";     // light_mode
inline constexpr const char* kIconDarkMode = "\uE51C";      // dark_mode
inline constexpr const char* kIconBrightnessLow = "\uE3E4"; // flare: a small sun, the brightness slider's low end
inline constexpr const char* kIconBrightnessHigh = "\uE81A";  // sunny: a large sun, the slider's high end
inline constexpr const char* kIconBedtime = "\uF159";       // bedtime: sleep schedule
inline constexpr const char* kIconAutoDim = "\uE1AB";       // brightness_auto: auto-dim
inline constexpr const char* kIconNightShift = "\uE1C6";    // wb_twilight: Night Shift (warm evening colours)
inline constexpr const char* kIconColour = "\uE40A";        // palette: colour adjustment
inline constexpr const char* kIconRotation = "\uF2D5";      // screen_rotation: rotation
inline constexpr const char* kIconBirthday = "\uE7E9";      // cake: a birthday (the "Födelsedagar" row)
inline constexpr const char* kIconAdd = "\uE145";           // add: add one to a list ("Lägg till …")
inline constexpr const char* kIconQrCode = "\uEF6B";        // qr_code: the phone setup page ("Ställ in med telefonen")
// Task 38 (proposed): the place search's row kinds (GLOSSARY "Place"); a stop's row keeps its vehicle icon.
inline constexpr const char* kIconAddress = "\uF1DB";       // location_on: a street address
inline constexpr const char* kIconPlace = "\uEA40";         // apartment: a place of interest (a workplace, a hospital)
// The destination pin (GLOSSARY "Destination pin"): the end of the big countdown's timeline, the place's door (owner
// 2026-12-10: "[GPSIcon (to represent destination)]"). The same glyph as kIconAddress (already in the fonts).
inline constexpr const char* kIconDestination = kIconAddress;
// The weather card (a variant, owner 2026-12-13; GLOSSARY "Weather icon"): the weather itself is a colour image
// (ui_kit/weather_icons.h, owner 2026-12-13 evening); unknown weather is this quiet glyph.
inline constexpr const char* kIconThermometer = "\uF076";        // thermostat: unknown weather
// Inställningar › Väder's row (GLOSSARY "Weather settings"): a glyph like every settings icon, in the accent colour.
inline constexpr const char* kIconWeather = "\uF172";            // partly_cloudy_day

}  // namespace ui_kit
