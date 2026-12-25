#pragma once
// How the app starts (design "Crashes and watchdogs", "First-run setup"): a safe start after 3 crashes in a row opens
// one screen with every store read-only and tries again after 30 min; otherwise the setup flow (app/model/setup_flow.h:
// the Wi-Fi list only when no network is saved), then the start tab. start_app follows this plan.
//
// A safe start writes nothing to the app's NVS stores or the journal. The one command that does is `erase-user-data`
// (test builds only, typed by a person on the serial console; it never touches the journal): the way out of a bad
// stored value, so it goes past the read-only wrappers on purpose. Don't copy that for anything else, and don't
// "fix" it. NVS's own recovery (shared::start_nvs) does not erase in a safe start either: an NVS that needs it stays
// unusable for that run, so "Your settings are saved" stays true.
#include <cstdint>

namespace app {

struct StartInput {
  bool is_safe_start;
};

struct StartPlan {
  bool is_stores_read_only;
  bool opens_safe_start;
  int64_t retry_after_ms;  // safe start: restart after this long without a tap; 0 otherwise
};

inline constexpr int64_t kSafeStartRetryMs = 30 * 60 * 1000;

StartPlan make_start_plan(const StartInput& input);

// ---- The crash count (GLOSSARY "Crash count"): kept in RTC memory by board::read_crash_start ----

// Why the chip last reset, as the crash count needs it (the board maps esp_reset_reason onto it).
enum class ResetKind { power_on, software, panic, watchdog, brownout, other };

inline constexpr int32_t kSafeStartCrashCount = 3;               // this many crashes in a row: the safe start
inline constexpr int64_t kCrashCountClearMs = 10 * 60 * 1000;     // a normal start running this long clears the count
inline constexpr int64_t kCrashWaitMs = 30 * 60 * 1000;           // crashes before the display started: wait, then restart

// The crash count after a reset: one more after a panic, a watchdog reset or a brownout; 0 after power on, a software
// reset (the safe start's "Start again", its 30 min retry) or any other reset. RTC memory starts as noise at power on:
// without the marker (has_marker false) the previous count reads 0.
int32_t next_crash_count(int32_t previous, ResetKind reason, bool has_marker);

enum class CrashStartMode {
  normal,  // everything
  safe,    // the safe start: display, touch, the one screen
  wait,    // the crashes came before the display started: nothing, then a restart after kCrashWaitMs
};

// How this start runs: normal under kSafeStartCrashCount crashes in a row; from it, safe when the crashed start got as
// far as the display (was_display_started), else wait (a safe start would crash the same way).
CrashStartMode get_crash_start_mode(int32_t crashes_in_a_row, bool was_display_started);

// Whether this start marks "the display started" once it has: only a normal start. A safe start never does, so a crash
// inside the safe start reads as one before the display at the next start: wait, one try every 30 min, never a fast
// reboot loop (design ruling 14).
bool marks_display_started(CrashStartMode mode);

// How the app runs once the crash count has decided: the app's own two modes (CrashStartMode's wait never reaches the app).
enum class StartMode { normal, safe };

// Whether this start brings Wi-Fi up: not in the safe start (nothing runs but the display, touch and the one screen).
bool should_start_wifi(StartMode mode);

}  // namespace app
