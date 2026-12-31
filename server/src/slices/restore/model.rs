//! What a restore replays (spec "Replay", modes in plan 1): pure, from the log's entries after the copy's place.

use crate::slices::db::{LoggedChange, Owner};

/// How a restore treats the change log.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Mode {
    /// Every change after the copy comes back (the copy must be covered).
    Default,
    /// The copy as it was, keeping what a board, a picture, an account, a device, a token or the HA options brought
    /// and every set and session; the other web and MCP edits stay out.
    NoReplay,
}

/// The entries to replay, in order.
#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct ReplayPlan {
    /// The numbers of the entries to replay.
    pub apply: Vec<i64>,
    /// Of `apply`, the server-written `records` entries replayed with only their `set` and `session` versions and
    /// the records they create (an exercise a set names comes back as first made; later edits of it stay out).
    pub sets_only: Vec<i64>,
    /// Server-written record versions of other kinds: left out unless they create a record.
    pub skipped_server_edits: usize,
}

/// The kinds of server-written versions `NoReplay` still brings back (re-review R1: a logged set is never lost).
pub const KEPT_KINDS: &[&str] = &["set", "session"];

/// The `by` scopes of a credentialed (server-written) edit.
const SERVER_SCOPES: &[&str] = &["web:", "web-session:", "mcp:", "device:"];

/// What to replay of `entries` (the log after the copy's place, voided ones left out).
pub fn plan(
    entries: &[LoggedChange],
    mode: Mode,
    covered: bool,
    server_writer: &str,
) -> ReplayPlan {
    let mut p = ReplayPlan::default();
    if !covered {
        return p;
    }
    for e in entries {
        if e.owner == Owner::Log {
            continue;
        }
        if mode == Mode::NoReplay && e.owner == Owner::Records {
            let versions = e.body["records"].as_array().cloned().unwrap_or_default();
            // By the versions' writer, and by the entry's scope: a credentialed edit (web, MCP, a device's command)
            // is the server's; a board's push is `device-writer:`.
            let by_server = versions
                .iter()
                .any(|v| !server_writer.is_empty() && v["writer"].as_str() == Some(server_writer))
                || SERVER_SCOPES.iter().any(|p| e.by.starts_with(p));
            if by_server {
                let kept = versions
                    .iter()
                    .filter(|v| v["kind"].as_str().is_some_and(|k| KEPT_KINDS.contains(&k)))
                    .count();
                p.skipped_server_edits += versions.len() - kept;
                // Replayed in any case: a version that creates a record comes back (the build knows which).
                p.apply.push(e.n);
                p.sets_only.push(e.n);
                continue;
            }
        }
        p.apply.push(e.n);
    }
    p
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    const SERVER: &str = "5555555555555555555555555555555a";
    const DEVICE: &str = "dddddddddddddddddddddddddddddddd";

    fn e(n: i64, owner: Owner, kind: &str, body: serde_json::Value) -> LoggedChange {
        LoggedChange {
            n,
            at_ms: 0,
            by: "test".into(),
            owner,
            kind: kind.into(),
            body,
        }
    }

    fn versions(n: i64, writer: &str, kinds: &[&str]) -> LoggedChange {
        let records: Vec<_> = kinds
            .iter()
            .map(|k| json!({"id": "a".repeat(32), "kind": k, "writer": writer, "data": {}}))
            .collect();
        e(n, Owner::Records, "versions", json!({ "records": records }))
    }

    fn every_owner() -> Vec<LoggedChange> {
        vec![
            versions(5, DEVICE, &["set", "session"]),
            versions(6, SERVER, &["exercise"]),
            e(7, Owner::Pictures, "added", json!({})),
            e(8, Owner::Accounts, "created", json!({})),
            e(9, Owner::Devices, "paired", json!({})),
            e(10, Owner::McpAccess, "created", json!({})),
            e(11, Owner::HomeAssistant, "options", json!({})),
            e(12, Owner::Log, "restored", json!({})),
            versions(13, SERVER, &["set", "exercise"]),
        ]
    }

    #[test]
    fn plan_default_replays_everything_after_the_copy() {
        let p = plan(&every_owner(), Mode::Default, true, SERVER);
        assert_eq!(p.apply, [5, 6, 7, 8, 9, 10, 11, 13]);
        assert!(p.sets_only.is_empty());
        assert_eq!(p.skipped_server_edits, 0);
    }

    #[test]
    fn plan_no_replay_skips_only_server_written_records() {
        let p = plan(&every_owner(), Mode::NoReplay, true, SERVER);
        // Server-written entries are replayed for their sets and the records they create only.
        assert_eq!(p.apply, [5, 6, 7, 8, 9, 10, 11, 13]);
        assert_eq!(p.sets_only, [6, 13]);
        assert_eq!(
            p.skipped_server_edits, 2,
            "the exercise in 6 and the one in 13"
        );
    }

    #[test]
    fn no_replay_keeps_web_and_mcp_sets() {
        let entries = vec![
            versions(5, SERVER, &["set"]),
            versions(6, SERVER, &["session"]),
            versions(7, SERVER, &["exercise"]),
        ];
        let p = plan(&entries, Mode::NoReplay, true, SERVER);
        assert_eq!(p.apply, [5, 6, 7]);
        assert_eq!(p.sets_only, [5, 6, 7]);
        assert_eq!(p.skipped_server_edits, 1);
    }

    #[test]
    fn a_web_or_mcp_entry_counts_as_server_written_by_its_scope() {
        let mut web = versions(5, "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee", &["exercise"]);
        web.by = "web:1".into();
        let mut mcp = versions(6, "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee", &["exercise"]);
        mcp.by = "mcp:3".into();
        let mut push = versions(7, DEVICE, &["exercise"]);
        push.by = format!("device-writer:{DEVICE}");
        let p = plan(&[web, mcp, push], Mode::NoReplay, true, SERVER);
        assert_eq!(p.apply, [5, 6, 7]);
        assert_eq!(p.sets_only, [5, 6], "the board's push is replayed whole");
        assert_eq!(p.skipped_server_edits, 2);
    }

    #[test]
    fn plan_uncovered_replays_nothing() {
        let p = plan(&every_owner(), Mode::NoReplay, false, SERVER);
        assert!(p.apply.is_empty());
        assert!(p.sets_only.is_empty());
        let p = plan(&every_owner(), Mode::Default, false, SERVER);
        assert!(p.apply.is_empty());
    }
}
