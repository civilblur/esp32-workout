#pragma once
// What the boot screen shows (GLOSSARY "Boot screen"; mockup Boot.dc.html), as words: no LVGL, so the host tests
// build the mapping (app/ui/boot_view_copy.h). ui_kit/ui/boot_screen.h draws it and moves what moves.
#include <string>
#include <vector>

namespace ui_kit {

// The state colour: cyan while scanning and clear, amber from CLOUDING, red-magenta for the safe start only
// (palette.h, BootRgb).
enum class BootTone { clear, clouded, safe };

// A boot line's status: the label colour (done), the state colour with the block caret (pending), dim (skipped), or
// warn (CAN'T JOIN, NOT SET UP).
enum class BootLook { done, pending, skipped, warn };

struct BootLine {
  std::string name;    // DISPLAY; empty: a row under the line above (the network's name, "Can't read")
  std::string status;  // OK, 1284, JOINING; the name row: the network's name as given (never upper-cased)
  BootLook look = BootLook::done;
};

struct BootReadout {
  std::string label;  // LAST SESSION
  std::string value;  // "2", "--"
  std::string unit;   // " DAYS AGO", " / 2"; empty for none
  bool is_known = false;  // false: the value dim ("--")
};

struct BootView {
  BootTone tone = BootTone::clear;
  bool is_scanning = true;      // the rings turn and the band runs; false: the rings locked on the ticks
  std::string clock;            // the status bar's clock: "--:--" until the time is known
  bool is_clock_known = false;  // the clock in the label colour (else dim)
  std::string ring_tag;         // 係数
  std::string ring_label;       // COEFFICIENT
  std::string hero;             // "--", "67", "3": a number counts up from 0 when it first shows lit
  bool is_lit = false;          // the number, the hue and the verdict in the state colour with the glow (else dim)
  std::string hue_tag;          // 色相; empty in a safe start
  std::string hue;              // SCANNING, CLEAR, CLOUDED, IN A ROW
  std::vector<BootLine> lines;
  std::vector<BootReadout> readouts;  // LAST SESSION, THIS WEEK; none in a safe start
  std::string note;                   // under the lines (the safe start's "Your settings are saved.")
  // The verdict block (not in a safe start; with the clock skipped only the detail, or nothing).
  std::string verdict_tag;    // 判定
  std::string verdict_label;  // VERDICT
  std::string verdict;        // NOT A TARGET
  std::string detail;         // TRIGGER LOCKED, "7 days without training"
  bool is_detail_label = false;  // the detail in the label role and the state colour (else body, dim)
  // The safe start's block (empty otherwise): its title, what started, and the one action.
  std::string safe_title;
  std::string safe_detail;
  std::string retry;
};

}  // namespace ui_kit
