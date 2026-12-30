# home_assistant

Login flow, tokens, WebSocket, entity watch, actions, mDNS, entity picker. Namespace `home_assistant`.

Built (pure models only, copied from esp32-music-display): the Home Assistant URL (`model/ha_url.h`), the login flow
(`model/login_flow.h`), the session and its records (`model/ha_session.h`), the WebSocket messages
(`model/ws_protocol.h`), the watched entities (`model/entity_table.h`), the entity picker's
options, filter and rows (`model/entity_options.h`, `model/entity_filter.h`, `model/entity_picker.h`,
`model/value_placeholder.h`), custom labels (`model/entity_label.h`), the picker domains (`model/entity_domains.h`), the
Date header's time (`model/http_date.h`) and the media player mapping (`model/media_player_mapping.h`). Written new:
the path the HTTP client logs (`model/http_log.h`: never the host or the query; a request's `log_path` instead of a
personal path such as a notify action's).

Ports: `port/http_client.h`, `port/ha_connection.h`, `port/ha_discovery.h` (the WebSocket port is `shared/port/ws_client.h`);
their host fakes: `tests/host/fakes/fake_ha_*.h`, `fake_ws_client.h`.

Service: `service/ha_service.h` (`HaService`): login, two-factor, the session and its token refresh, the WebSocket
with its backoff, entity watches (one `subscribe_entities`, sent again after each reconnect; states in the quiet window
are `is_resent`), actions, `fetch_resource` / `post_resource`, LOG OUT with the refresh token's revocation, and the
outgoing allowlist (`shared/service/outgoing_gate.h`: Home Assistant's URL, a login in progress, the server address).
`service/ha_media_source.h` (`HaMediaSource`): the media player as the app's `media::MediaSource` (watcher "media",
once per distinct entity of the media player, playback control, volume control and every Alarm speaker; commands to the
playback control, the volume to the volume control;
`on_changed` only on a real change, `on_position` each second while playing; the status through `set_status`, from
`app::AppPorts::on_ha_status`). The `ha_settings` record's codec: `model/ha_settings_record.h` (`read_ha_settings`).
`service/rest_alarm_sender.h` (`RestAlarmSender`, written new: NERV OS has no announce): the rest alarm on Home
Assistant (notify, or the rest alarm sound on the server played as an announcement with play_media, and its
media_stop at Alarm stops after or a tap), its rules and bodies in `model/rest_alarm.h`; its row and page in
`ui/rest_alarm_views.h` and `ui/rest_alarm_page.h`.

Device adapters (`adapter/`): `EspHttpClient` (worker `ha_http`) and `MdnsHaDiscovery`; the WebSocket one is
`shared/adapter/esp_ws_client.h`. `firmware/main` makes them and the service; the app starts it at the first link up
(`app/service/ha_start.h`), never in a safe start. Feature doc: `docs/features/home_assistant.md`.

Pages (`ui/`): the Home Assistant page (`ui/ha_page.h`, HomeAssistant.dc.html; GLOSSARY "Home Assistant page"), built
from `ui/ha_view.h` (`make_ha_view`, pure and host-tested; also the Settings row's value, `make_ha_row_value`). A
login's error is a `LoginError` kind (`model/login_flow.h`); `ui/ha_view_copy.cpp` gives it its copy row. The page's
controller is `app/src/ui/ha_controller.h`; sim scenarios `ha.*` (sim/scenarios/sim_scenarios_home_assistant.cpp) on
`demo::DemoHomeAssistant`. The entity picker (GLOSSARY "Entity picker", EntityPicker.dc.html): a layer opened by
`open_entity_picker` (`ui/entity_picker_page.h`) from a `PickerSpec`, its options from `service/entity_picker_source.h`
(`/api/states` under the 2 MB cap, or `/api/services` for notify; parsed once into std::pmr strings), what it shows
from `ui/entity_picker_view.h` (pure, host-tested; `ui/entity_picker_copy.cpp`); ui_kit's `open_search_layer` docks its
keyboard; sim scenarios `picker.*` (sim/scenarios/sim_scenarios_entity_picker.cpp). No Settings row opens it yet
(plans 6b, 6c). Not built yet: the non-administrator notice. Spec:
`docs/superpowers/specs/2026-12-25-home-assistant-design.md` → "6a".
