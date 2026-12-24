#pragma once
// Shared by the scenarios of the tab screens (the frame's five tabs): the layout check and the tab bar's
// navigation between scenarios.
#include "app_shell/frame.h"

namespace sim {

// Fails the scenario (set_sim_scenario_failed) when anything in the active tab screen's content area comes within
// 4 px of the tab bar's top (or below it) or past the screen's sides, or when two neighbours in a flex row overlap. what names the area in
// the failure message, e.g. "home layout".
void check_tab_layout(const char* what);

// Fails the scenario when anything on the active screen (a setup or settings page, no tab bar) leaves the screen,
// sticks out of a box that doesn't scroll (clipped text), shows over the keyboard, or when two neighbours in a flex
// row overlap. What runs past a scroll area is fine: it is out of sight until scrolled.
void check_page_layout(const char* what);

}  // namespace sim
