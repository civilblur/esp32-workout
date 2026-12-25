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

Device adapters (`adapter/`, not wired into the app yet): `EspHttpClient` (worker `ha_http`) and `MdnsHaDiscovery`;
the WebSocket one is `shared/adapter/esp_ws_client.h`.

Not built yet: the pages. The login error words
(`make_login_error_text`) are still the source's English text, not copy rows; no screen shows them yet. Spec:
`docs/superpowers/specs/2026-12-25-home-assistant-design.md` → "6a".
