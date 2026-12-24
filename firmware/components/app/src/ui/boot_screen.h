#pragma once
// The boot screen's ownership inside the app slice (show_boot_screen is in app/app.h).

namespace app::ui {

// Frees the boot screen once another screen is the active one; does nothing while it still is, or when none is shown.
void release_boot_screen();

}  // namespace app::ui
