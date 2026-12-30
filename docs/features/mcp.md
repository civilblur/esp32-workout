# MCP endpoint

An AI assistant reads and writes the training records through the server's MCP endpoint (GLOSSARY "MCP endpoint"),
with its own MCP token (GLOSSARY "MCP token"), made and removed in the web app's Settings. The owner's words
(`docs/OWNER-NOTES.md`, 2026-12-29): "One home is fine and I'd like to add MCP"; "Make it read write".

Design: `docs/superpowers/specs/2026-12-29-server-slices-and-mcp-design.md` ("MCP endpoint"). Contract:
`protocol/README.md` ("MCP tokens", "MCP endpoint"). Connecting: `server/README.md` ("Connecting an assistant").

## What it does

- **Reads:** the exercises, the routines and the rotation, the sessions and their sets, the training settings, and
  the stats as the Stats page shows them.
- **Writes:** log a set, correct a set, hide or show an exercise, routine, session or set, and save an exercise, a
  routine or the rotation. Each goes through the records owner (`server/src/slices/records`) as a web write does:
  the conflict rule, the content rules (no control characters, the editors' limits), and a logged set is never
  changed in place or lost (REQUIREMENTS P1, Y3; protocol W41). The board pulls them like any web edit.
- **Retries store once:** a call that makes something carries a request id; the same call again within 15 minutes
  (after a lost reply) answers with what it made, and a request id used for something else is refused.
- **Never:** accounts, devices, pairing, Home Assistant, pictures, equipment, the training settings' changes, or the
  tokens. No session start or end: a session starts with its first set and ends when no set was logged for the
  session gap (the training settings' `session_gap_min`, 120 minutes by default).

## Deliberate limits

- **No MCP 2025-03-26.** A legacy request (2025-11-25, 2025-06-18) other than `initialize` and notifications must
  carry `MCP-Protocol-Version`. Those revisions say a server SHOULD assume 2025-03-26 when the header is missing;
  this server does not serve 2025-03-26, so it answers 400 with JSON-RPC `-32022` and the versions it serves
  (`supported`, `requested`) instead of a fallback (plan 2 review finding 8). Claude Code 2.1.357 uses the modern
  era, which this does not touch.
- **Idempotent hints.** Only `set_hidden` and `save_rotation` say `idempotentHint: true`; `log_set`,
  `correct_set` and the creates repeat only with the same `request_id` within 15 minutes.
- **Last use to the minute.** A token's last use is written at most once a minute, so a call is not a write.

## Where it lives

| Part | Where |
| --- | --- |
| The `/mcp` transport (both MCP eras, JSON-RPC, the checks) | `server/src/mcp/` (`mod.rs`, `rpc.rs`, `era.rs`) |
| The tools | `server/src/mcp/tools.rs` |
| Views and commands | `server/src/slices/training/` (no tables; writes through `records.edit`) |
| The tokens | `server/src/slices/mcp_access/` (owner of `mcp_tokens`), routes `server/src/api/mcp_tokens.rs` |
| Content rules | `server/src/slices/records/model.rs` `check_content` |
| Settings card | `server/web/src/app/pages/settings/McpTokensSection.tsx`, `McpTokenLayer.tsx` |

## Owner questions (defaults built; each in one place)

| # | Default | Where |
| --- | --- | --- |
| Q1 | Clients with a fixed `Authorization: Bearer` header (Claude Code), LAN or Tailscale; no OAuth | `server/src/mcp/mod.rs` `bearer` |
| Q2 | No session start or end tool | `server/src/mcp/tools.rs` `list` |
| Q3 | Settings read only; equipment not reachable | `server/src/mcp/tools.rs` `list` |
| Q4 | Every token reads and writes | `server/src/slices/mcp_access/mod.rs` |
| Q5 | A set is logged now; a new session's day within one day of the server's date | `server/src/slices/training/model.rs` `DAY_SLACK` |
| Q6 | Board pushes keep their checks; the content rules are for web and MCP writes | `server/src/slices/records/mod.rs` `push` |

## Checked with

- **Claude Code 2.1.357, 2026-12-29** (plan 2 Task 13): a test server on `127.0.0.1:18795` with an empty data folder,
  one account and one token; a one-off `claude -p --strict-mcp-config --mcp-config <file> --allowedTools
  "mcp__workout-test__list_exercises,mcp__workout-test__log_set" -- "<prompt>"` (in 2.1.357 the prompt goes after
  `--` when `--allowedTools` comes before it), so no configuration of the owner's was written. It used the **modern
  era** (the server logged `server/discover`, `tools/list`, `list_exercises`, `log_set`, each `ok`), listed the 15
  exercises and logged one set (Bench press, 20 kg × 8, a new session dated that day, both seen in `GET
  /api/v1/changes`). With the token removed the same run got 401 and loaded no tools; nothing was written, and no
  OAuth or HTML error came up.
- The end-to-end walk `server/web/e2e/mcp.spec.ts` checks a token made in Settings against both eras and its removal.
