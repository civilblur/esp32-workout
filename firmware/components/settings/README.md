# settings

The SETTINGS tab (Settings.dc.html) and its About page.

- `model/settings_rules.h`: the steppers' limits, the `settings` record a change writes, and the theme (NVS `app` /
  `theme`).
- `ui/settings_view.h`: the tab as plain data (`make_settings_view`, host-tested).
- `ui/settings_page.h`: the widgets (`fill_settings`, `update_settings` in place) and `open_about`.
- The controller is the app slice's (`components/app/src/ui/settings_controller.cpp`): a step shows at once and one
  record is written 1.5 s after the last tap; a theme change repaints the screen.
- Weight chips, Handles and Wi-Fi show their values; their pages come with plan 3c Tasks 2 and 3.
