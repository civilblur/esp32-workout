# sync

Outbox, server client, sync state.

Built (pure): the wire codec (`model/sync_wire.h`, checked against `protocol/fixtures`), the typed server address
(`model/server_address.h`), the sync rules (`model/sync_rules.h`: what each push, pull and pair reply means, the
sizes, the retry waits, pulled records in chunks that skip a record the journal refuses) and the sync state with its
words (`model/sync_status.h`, `ui/sync_status_text.h`). Namespace `server_sync`. The client is not built yet. Plan: `docs/superpowers/specs/2026-12-24-workout-app-design.md` → "Firmware slices".
