#pragma once
// The boot screen (GLOSSARY "Boot screen"; mockup Boot.dc.html): the status line "SIBYL SYSTEM OS V<x.y.z>" and its
// clock, the reticle (two rings round the training coefficient), the boot lines, the readouts and the verdict; in a
// safe start the restarts, SAFE START and START AGAIN. app/ui/boot_view_copy.h says what it shows (ui_kit/boot_view.h).
//
// What moves, and nothing else (the mockup's WHAT MOVES), each redrawing only its own small area: the rings turn while
// the view is scanning (outer 1 turn in 6 s, inner the other way in 4 s, 25 frames a second, only the annulus is
// redrawn), and ease into the lock on the ticks in 300 ms when it stops; the boot lines type at 1 character per 20 ms
// with a block caret; one scan band (24 px) runs top to bottom, 2.4 s a pass, while scanning; the number counts up
// from 0 in 600 ms (ease-out) when it first lights, then the hue and the verdict fade in (200 ms). The glow behind the
// number is one shadowed circle (LVGL has no text shadow). Every timer and animation ends with the screen (deleted
// with it) or when there is nothing left to move.
#include <functional>
#include <string>

#include "lvgl.h"
#include "ui_kit/boot_view.h"

namespace ui_kit {

// Builds the boot screen showing view (its lines already typed) and loads it. Returns the screen.
lv_obj_t* make_boot_screen(const BootView& view);

// Shows view on a screen make_boot_screen made: a new line types, a status changes in place, the number counts up
// when it first lights, the rings lock when scanning ends. on_retry: START AGAIN's action (safe start); empty: none.
// False, with nothing changed, when screen is not a boot screen.
bool update_boot_screen(lv_obj_t* screen, const BootView& view, std::function<void()> on_retry = {});

// Whether anything on a boot screen still moves (a timer or an animation runs): the simulator's check that motion
// stops. False for any other object.
bool is_boot_screen_moving(lv_obj_t* screen);

// The heading the boot screen shows ("SIBYL SYSTEM OS V1.0.0"), for the boot log.
std::string boot_heading_text();

}  // namespace ui_kit
