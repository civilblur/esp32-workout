# home_assistant

Login flow, tokens, WebSocket, entity watch, actions, mDNS, entity picker. Namespace `home_assistant`.

Built (pure models only, copied from esp32-music-display): the Home Assistant URL (`model/ha_url.h`), the login flow
(`model/login_flow.h`), the session and its records (`model/ha_session.h`), the WebSocket messages
(`model/ws_protocol.h`), the watched entities (`model/entity_table.h`), the entity picker's
options, filter and rows (`model/entity_options.h`, `model/entity_filter.h`, `model/entity_picker.h`,
`model/value_placeholder.h`), custom labels (`model/entity_label.h`), the picker domains (`model/entity_domains.h`), the
Date header's time (`model/http_date.h`) and the media player mapping (`model/media_player_mapping.h`).

Ports: `port/http_client.h`, `port/ha_connection.h`, `port/ha_discovery.h` (the WebSocket port is `shared/port/ws_client.h`);
their host fakes: `tests/host/fakes/fake_ha_*.h`, `fake_ws_client.h`.

Service: `service/ha_service.h` (`HaService`): login, two-factor, the session and its token refresh, the WebSocket
with its backoff, entity watches (one `subscribe_entities`, sent again after each reconnect; states in the quiet window
are `is_resent`), actions, `fetch_resource` / `post_resource`, LOG OUT with the refresh token's revocation, and the
outgoing allowlist (`shared/service/outgoing_gate.h`: Home Assistant's URL, a login in progress, the server address).

Device adapters (`adapter/`): `EspHttpClient` (worker `ha_http`) and `MdnsHaDiscovery`; the WebSocket one is
`shared/adapter/esp_ws_client.h`. `firmware/main` makes them and the service; nothing starts the connection yet
(plan 6a Task 9).

Pages (`ui/`): the Home Assistant page (`ui/ha_page.h`, HomeAssistant.dc.html; GLOSSARY "Home Assistant page"), built
from `ui/ha_view.h` (`make_ha_view`, pure and host-tested; also the Settings row's value, `make_ha_row_value`). A
login's error is a `LoginError` kind (`model/login_flow.h`); `ui/ha_view_copy.cpp` gives it its copy row. The page's
controller is `app/src/ui/ha_controller.h`; sim scenarios `ha.*` (sim/scenarios/sim_scenarios_home_assistant.cpp) on
`demo::DemoHomeAssistant`. Not built yet: the entity picker (Task 8) and the non-administrator notice. Spec:
`docs/superpowers/specs/2026-12-25-home-assistant-design.md` → "6a".
