# home_assistant

Login flow, tokens, WebSocket, entity watch, actions, mDNS, entity picker. Namespace `home_assistant`.

Built (pure models only, copied from esp32-music-display): the Home Assistant URL (`model/ha_url.h`), the login flow
(`model/login_flow.h`), the session and its records (`model/ha_session.h`), the WebSocket messages
(`model/ws_protocol.h`, `model/frame_assembler.h`), the watched entities (`model/entity_table.h`), the entity picker's
options, filter and rows (`model/entity_options.h`, `model/entity_filter.h`, `model/entity_picker.h`,
`model/value_placeholder.h`), custom labels (`model/entity_label.h`), the picker domains (`model/entity_domains.h`), the
Date header's time (`model/http_date.h`) and the media player mapping (`model/media_player_mapping.h`).

Not built yet: `HaService` (login, connection, watches, actions), the device adapters, the pages. The login error words
(`make_login_error_text`) are still the source's English text, not copy rows; no screen shows them yet. Spec:
`docs/superpowers/specs/2026-12-25-home-assistant-design.md` → "6a".
