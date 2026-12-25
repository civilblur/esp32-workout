# sync

Outbox, server client, sync state.

Built (pure): the wire codec (`model/sync_wire.h`, checked against `protocol/fixtures`) and the typed server address
(`model/server_address.h`). Namespace `server_sync`. The client and the sync state are not built yet. Plan: `docs/superpowers/specs/2026-12-24-workout-app-design.md` → "Firmware slices".
