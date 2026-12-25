# sync

Outbox, server client, sync state.

Built (pure): the wire codec (`model/sync_wire.h`, checked against `protocol/fixtures`), the typed server address
(`model/server_address.h`), the sync rules (`model/sync_rules.h`: what each push, pull and pair reply means, the
sizes, the retry waits, pulled records in chunks that skip a record the journal refuses) and the sync state with its
words (`model/sync_status.h`, `ui/sync_status_text.h`); `service/sync_service.h`: pairing and the sync cycle (push,
pull, the schedule) over the HTTP client and the journal writer (`docs/features/sync.md`); Settings → Server's pages (`model/pairing_entry.h`, `ui/server_view.h`,
`ui/server_page.h`; their controller is the app's). Namespace `server_sync`. Not yet run against a real server on the board: the
first pairing does that (`docs/RESUME.md`). Plan: `docs/superpowers/specs/2026-12-24-workout-app-design.md` → "Firmware slices".
