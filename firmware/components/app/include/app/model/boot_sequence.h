#pragma once
// The boot screen's order (GLOSSARY "Boot screen", "Boot line", "Training coefficient"; mockup Boot.dc.html, TIMINGS):
// pure, so every path through it is host-tested. The screen and the services are BootController's (app/src/ui).
//
//   DISPLAY, TOUCH                       OK as the screen shows (it is the display; the board started touch first)
//   TRAINING LOG                         pending until the training store is loaded, then its record count, or
//                                        "Can't read" under it when the journal is unavailable
//   NETWORK  a saved network:            SEARCHING → JOINING (the link joins) → CONNECTED
//                                        searching 10 s or joining 15 s without a link: CAN'T JOIN
//            no saved network:           NOT SET UP, then (1 s) the Wi-Fi setup pages (the list)
//   CLOCK    after CONNECTED or CAN'T JOIN: the time once the clock is known (it may be already); pending up to 10 s
//            after CONNECTED, then SKIPPED; SKIPPED at once after CAN'T JOIN when it is not known
//   the clock set: the coefficient resolves (count-up and fade, kBootResolveMs), is held kBootHoldMs, then HOME
//   CLOCK SKIPPED, or an unreadable training log: no verdict; HOME once the CLOCK line is final (after CAN'T JOIN:
//   kBootCantJoinMs later)
//   never before kBootMinShownMs (one band pass)
//
// A saved network that can't join ends on HOME, as the setup flow's boot_with_network always has (app/model/setup_flow.h):
// the network keeps retrying in the background. The safe start: DISPLAY and TOUCH OK, the rest SKIPPED, no exit
// (its own START AGAIN and the 30 min retry restart the board).
#include <cstdint>
#include <optional>
#include <variant>

namespace app {

// ---- Training coefficient ----

inline constexpr int32_t kTrainingCoefficientCap = 300;

enum class TrainingHue { clear, clouding, clouded };

// Days since the last session ÷ remind_after_days × 100, rounded (half up), 0 … kTrainingCoefficientCap.
// days_since_last: none without a session yet (0). remind_after_days 0 or less: the reminder is off (0). A negative
// day count (a session dated after today) is 0.
int32_t get_training_coefficient(std::optional<int32_t> days_since_last, int32_t remind_after_days);

// CLEAR under 100, CLOUDING 100 … 199, CLOUDED from 200.
TrainingHue get_training_hue(int32_t coefficient);

// ---- The boot sequence ----

inline constexpr int64_t kBootMinShownMs = 2'400;   // one scan band pass
inline constexpr int64_t kBootSearchMs = 10'000;    // SEARCHING at most
inline constexpr int64_t kBootJoinMs = 15'000;      // JOINING at most
inline constexpr int64_t kBootClockMs = 10'000;     // CLOCK pending at most
inline constexpr int64_t kBootResolveMs = 800;      // the count-up (600 ms) and the fade (200 ms)
inline constexpr int64_t kBootHoldMs = 1'500;       // the verdict held, then HOME
inline constexpr int64_t kBootCantJoinMs = 1'000;   // CAN'T JOIN or NOT SET UP held

enum class BootNetwork { waiting, searching, joining, connected, cant_join, not_set_up, skipped };
enum class BootClock { waiting, pending, set, skipped };  // waiting: the line is not shown yet
enum class BootExit { none, home, setup };

struct BootState {
  bool is_safe_start = false;
  int64_t shown_ms = 0;                 // uptime when the screen came up
  std::optional<int32_t> record_count;  // the TRAINING LOG line: none while it loads
  bool is_log_unreadable = false;       // the journal is unavailable: the line says so instead of the count
  BootNetwork network = BootNetwork::waiting;
  BootClock clock = BootClock::waiting;
  bool is_clock_known = false;          // the clock service knows the time (the CLOCK line may not be shown yet)
  int64_t network_since_ms = 0;         // when the NETWORK line took its status
  int64_t clock_since_ms = 0;           // when the CLOCK line took its status
};

struct BootTrainingLoaded {
  int32_t record_count = 0;
  bool is_unreadable = false;
};
struct BootNetworkStarted {
  bool has_saved_network = false;
};
struct BootLinkJoining {};    // the link reports a join started (also a retry)
struct BootLinkConnected {};  // the link is up
struct BootClockKnown {};     // the clock service knows the time
struct BootTick {};           // the time moved on (a deadline came)

using BootEvent =
    std::variant<BootTrainingLoaded, BootNetworkStarted, BootLinkJoining, BootLinkConnected, BootClockKnown, BootTick>;

// The screen as it comes up at now_ms: DISPLAY and TOUCH OK, the training log loading (a safe start: the rest
// SKIPPED).
BootState make_boot_state(bool is_safe_start, int64_t now_ms);

// One event at now_ms (uptime). The timeouts due by now_ms apply first. An event a state doesn't take changes nothing
// (a late link after CAN'T JOIN, a second start).
BootState next_boot_state(BootState state, const BootEvent& event, int64_t now_ms);

// Where the screen goes at now_ms: nowhere yet, HOME, or the Wi-Fi setup pages.
BootExit get_boot_exit(const BootState& state, int64_t now_ms);

// The next uptime at which a BootTick changes something (a timeout, the exit); none while only an event can.
std::optional<int64_t> get_boot_deadline(const BootState& state);

// Whether a line is still pending (the rings turn, the band runs). False once the CLOCK line is final and in a
// safe start.
bool is_boot_scanning(const BootState& state);

}  // namespace app
