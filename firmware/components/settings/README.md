# settings

The SETTINGS tab (Settings.dc.html), its About page and the equipment pages (Weight plates, Handles, one handle).

- `model/settings_rules.h`: the steppers' limits, the `settings` record a change writes, and the theme (NVS `app` /
  `theme`).
- `model/equipment_draft.h`: the plates and the handle while they are edited, and the records SAVE writes (a plate at
  count 0 is hidden, one record per weight; one default handle).
- `ui/equipment_view.h`, `ui/equipment_pages.h`: those pages as plain data and as widgets.
- `ui/settings_view.h`: the tab as plain data (`make_settings_view`, host-tested).
- `ui/settings_page.h`: the widgets (`fill_settings`, `update_settings` in place) and `open_about`.
- The controller is the app slice's (`components/app/src/ui/settings_controller.cpp`): a step shows at once and one
  record is written 1.5 s after the last tap; a theme change repaints the screen.
- The equipment pages' controller is `components/app/src/ui/equipment_controller.cpp`.
- `ui/wifi_view.h`, `ui/wifi_page.h`: the Wi-Fi page; its controller is
  `components/app/src/ui/wifi_settings_controller.cpp`. See `docs/features/settings.md`.
