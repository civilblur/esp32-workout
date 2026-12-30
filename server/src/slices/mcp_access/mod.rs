//! Owner of `mcp_tokens` (spec "Access: the MCP token"): the named, revocable secrets an AI assistant sends to the
//! MCP endpoint. Made and removed from a web session; a token is shown once and only its SHA-256 is stored.
//!
//! A token belongs to the account that made it: it ends when that account is removed (its row goes with it) or its
//! password changes (as the account's other web sessions do), checked on every use through
//! `accounts::account_stamp`, so it holds even with foreign keys off or an account id given again.

mod model;
pub mod seams;
mod store;

use crate::clock::Clock;
use crate::ids::{random_hex, sha256_hex};
use crate::slices::accounts::{WebSession, account_stamp};
use crate::slices::db::{
    Change, Credential, LoggedChange, Owner, Reader, Store, StoreError, sealed,
};
use serde::Serialize;
use serde_json::json;
use std::sync::Arc;

/// Every MCP token starts with this; the rest is 64 lower-case hex characters (32 random bytes).
pub const TOKEN_PREFIX: &str = "sibyl_mcp_";
/// At most this many live tokens.
pub const MAX_TOKENS: usize = 20;
/// `last_used_ms` moves at most this often: Settings shows it to the minute, and a write per call would make every
/// `/mcp` request a write transaction (plan 2 review finding 9).
pub const LAST_USED_GRAIN_MS: i64 = 60_000;

/// A live MCP token, as `authenticate` found it. Only this slice makes one. It is bound to the exact token (its hash),
/// not only to the row's id; ids are never given again (`AUTOINCREMENT`), so `mcp:<id>` never repeats either.
#[derive(Debug, Clone)]
pub struct McpAuth {
    token_id: i64,
    token_hash: String,
}

impl McpAuth {
    pub fn token_id(&self) -> i64 {
        self.token_id
    }
}

impl sealed::Sealed for McpAuth {}

impl Credential for McpAuth {
    /// Not removed, and its account still holds it. A token does not expire.
    fn is_live(&self, r: &Reader<'_>, _now_ms: i64) -> Result<bool, StoreError> {
        Ok(match store::by_hash(r.conn(), &self.token_hash)? {
            Some(t) if t.id == self.token_id => holder(r, &t)?.is_some(),
            _ => false,
        })
    }
    fn id_scope(&self) -> String {
        format!("mcp:{}", self.token_id)
    }
}

/// A token just made: the only time its text is known.
#[derive(Debug, Clone)]
pub struct NewToken {
    pub id: i64,
    pub name: String,
    pub token: String,
    pub created_at_ms: i64,
}

/// A live token as Settings lists it (never its text): `created_by` is the user name of the account that made it.
#[derive(Debug, Clone, Serialize, PartialEq, Eq)]
pub struct TokenRow {
    pub id: i64,
    pub name: String,
    pub created_by: String,
    pub created_at_ms: i64,
    pub last_used_ms: Option<i64>,
}

/// The user name of the account holding `t`: the account still exists and its password stamp is the one `t` was made
/// with. None when the account was removed or its password changed.
fn holder(r: &Reader<'_>, t: &store::Stored) -> Result<Option<String>, StoreError> {
    Ok(account_stamp(r, t.account_id)?
        .filter(|a| a.stamp == t.account_stamp)
        .map(|a| a.username))
}

/// The live tokens, oldest first.
fn live(r: &Reader<'_>) -> Result<Vec<TokenRow>, StoreError> {
    let mut out = Vec::new();
    for t in store::not_removed(r.conn())? {
        if let Some(created_by) = holder(r, &t)? {
            out.push(TokenRow {
                id: t.id,
                name: t.name,
                created_by,
                created_at_ms: t.created_at_ms,
                last_used_ms: t.last_used_ms,
            });
        }
    }
    Ok(out)
}

#[derive(Debug)]
pub enum AccessError {
    /// The name is not 1–64 characters after trimming, or holds a control character.
    BadName,
    /// A live token has this name already (exactly, after trimming): the list could not tell them apart.
    NameTaken,
    /// `MAX_TOKENS` are live already.
    TooMany,
    /// The web session ended.
    Unauthorized,
    Store(StoreError),
}

impl From<StoreError> for AccessError {
    fn from(e: StoreError) -> Self {
        AccessError::Store(e)
    }
}

pub struct McpAccess {
    db: Arc<Store>,
    clock: Arc<dyn Clock>,
}

impl McpAccess {
    pub fn new(db: Arc<Store>, clock: Arc<dyn Clock>) -> McpAccess {
        McpAccess { db, clock }
    }

    /// A new token named `name` (trimmed): the name first, then under one lock the session again, the count and the
    /// insert, so two at once never make a 21st.
    pub fn create(&self, who: &WebSession, name: &str) -> Result<NewToken, AccessError> {
        let name = model::clean_name(name).ok_or(AccessError::BadName)?;
        let token = format!("{TOKEN_PREFIX}{}", random_hex(32));
        let now = self.clock.now_ms();
        let hash = sha256_hex(&token);
        let id = self.db.lock().write(now, |tx| {
            let r = Reader::new(tx);
            if !who.is_live(&r, now)? {
                return Err(AccessError::Unauthorized);
            }
            let Some(account) = account_stamp(&r, who.account_id())? else {
                return Err(AccessError::Unauthorized);
            };
            let live = live(&r)?;
            if live.iter().any(|t| t.name == name) {
                return Err(AccessError::NameTaken);
            }
            if live.len() >= MAX_TOKENS {
                return Err(AccessError::TooMany);
            }
            let id = store::create(tx, &name, who.account_id(), &account.stamp, &hash, now)?;
            let change = Change {
                owner: Owner::McpAccess,
                kind: "created",
                by: who.id_scope(),
                body: json!({
                    "id": id,
                    "name": name,
                    "account_id": who.account_id(),
                    "account_stamp": account.stamp,
                    "token_hash": hash,
                    "created_at_ms": now,
                }),
            };
            Ok((id, vec![change]))
        })?;
        Ok(NewToken {
            id,
            name,
            token,
            created_at_ms: now,
        })
    }

    /// The live tokens, oldest first.
    pub fn list(&self) -> Result<Vec<TokenRow>, StoreError> {
        live(&Reader::new(&self.db.lock()))
    }

    /// False when there is no such token (an ended one, its account's password changed, still is one). `who` is
    /// checked again under the lock. Any web session may remove any token, as with devices. Removing twice keeps the first time
    /// and is true.
    pub fn revoke(&self, who: &WebSession, id: i64) -> Result<bool, AccessError> {
        let now = self.clock.now_ms();
        self.db.lock().write(now, |tx| {
            if !who.is_live(&Reader::new(tx), now)? {
                return Err(AccessError::Unauthorized);
            }
            let (exists, revoked) = store::revoke(tx, id, now)?;
            let changes = if revoked {
                vec![revoked_change(id, now, who.id_scope())]
            } else {
                Vec::new()
            };
            Ok((exists, changes))
        })
    }

    /// Ends every token that is not removed (a restore of a copy the change log does not cover), one logged
    /// `revoked` each; returns how many.
    // Called by the restore slice (plan 1 Task 10); the allow goes then.
    #[allow(dead_code)]
    pub(in crate::slices) fn revoke_all(&self, by: &str) -> Result<usize, StoreError> {
        let now = self.clock.now_ms();
        self.db.lock().write(now, |tx| {
            let ids: Vec<i64> = store::not_removed(tx)?.iter().map(|t| t.id).collect();
            let mut changes = Vec::new();
            for id in &ids {
                if store::revoke(tx, *id, now)?.1 {
                    changes.push(revoked_change(*id, now, by.to_string()));
                }
            }
            Ok::<_, StoreError>((changes.len(), changes))
        })
    }

    /// Replays an `mcp_access` change log entry (a restore): `created` with its id, `revoked`.
    // Called by the restore slice (plan 1 Task 10); the allow goes then.
    #[allow(dead_code)]
    pub(in crate::slices) fn replay(&self, e: &LoggedChange) -> Result<(), StoreError> {
        let bad = |what: &str| StoreError::Internal(format!("change log entry {}: {what}", e.n));
        let b = &e.body;
        let id = b["id"].as_i64().ok_or_else(|| bad("no id"))?;
        let text = |key: &str| b[key].as_str().ok_or_else(|| bad(&format!("no {key}")));
        self.db.lock().replay(e.n, |tx| match e.kind.as_str() {
            "created" => store::insert_with_id(
                tx,
                id,
                text("name")?,
                b["account_id"]
                    .as_i64()
                    .ok_or_else(|| bad("no account_id"))?,
                text("account_stamp")?,
                text("token_hash")?,
                b["created_at_ms"].as_i64().unwrap_or(0),
            ),
            "revoked" => store::revoke(tx, id, b["at_ms"].as_i64().unwrap_or(0)).map(|_| ()),
            other => Err(bad(&format!("unknown kind {other}"))),
        })
    }

    /// The live token of a bearer string, if any (anything not of the token's form is none at once); its
    /// `last_used_ms` moves to now.
    pub fn authenticate(&self, bearer: &str) -> Result<Option<McpAuth>, StoreError> {
        if !model::is_mcp_token(bearer) {
            return Ok(None);
        }
        let hash = sha256_hex(bearer);
        let now = self.clock.now_ms();
        let mut conn = self.db.lock();
        let Some(t) = store::by_hash(&conn, &hash)? else {
            return Ok(None);
        };
        if holder(&Reader::new(&conn), &t)?.is_none() {
            return Ok(None);
        }
        if t.last_used_ms
            .is_none_or(|last| now - last >= LAST_USED_GRAIN_MS)
        {
            conn.bookkeeping(|b| store::touch(b, t.id, now))?;
        }
        Ok(Some(McpAuth {
            token_id: t.id,
            token_hash: hash,
        }))
    }
}

fn revoked_change(id: i64, at_ms: i64, by: String) -> Change {
    Change {
        owner: Owner::McpAccess,
        kind: "revoked",
        by,
        body: json!({"id": id, "at_ms": at_ms}),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::clock::FixedClock;
    use crate::slices::db::seams::with_connection;

    const T0: i64 = 1_798_106_400_000;

    fn access() -> McpAccess {
        let db = Arc::new(Store::enforcing_for_tests().unwrap());
        with_connection(&db, |c| {
            c.execute(
                "INSERT INTO accounts (id, username, password_hash, created_at_ms) VALUES (1, 'owner', 'phc', 1)",
                [],
            )
        })
        .unwrap();
        McpAccess::new(db, Arc::new(FixedClock::new(T0)))
    }

    fn entry(n: i64, kind: &str, body: serde_json::Value) -> LoggedChange {
        LoggedChange {
            n,
            at_ms: T0,
            by: "web:1".into(),
            owner: Owner::McpAccess,
            kind: kind.into(),
            body,
        }
    }

    fn token_rows(a: &McpAccess) -> Vec<(i64, String, Option<i64>)> {
        with_connection(&a.db, |c| {
            let mut st = c
                .prepare("SELECT id, name, revoked_at_ms FROM mcp_tokens ORDER BY id")
                .unwrap();
            st.query_map([], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)))
                .unwrap()
                .map(|r| r.unwrap())
                .collect()
        })
    }

    #[test]
    fn replay_of_created_and_revoked_matches_the_original() {
        let a = access();
        let created = |id: i64, name: &str| {
            json!({"id": id, "name": name, "account_id": 1, "account_stamp": "s",
                   "token_hash": format!("hash{id}"), "created_at_ms": T0})
        };
        a.replay(&entry(2, "created", created(1, "Claude")))
            .unwrap();
        a.replay(&entry(3, "created", created(5, "Other"))).unwrap();
        a.replay(&entry(4, "revoked", json!({"id": 1, "at_ms": T0 + 1})))
            .unwrap();
        assert_eq!(
            token_rows(&a),
            [
                (1, "Claude".to_string(), Some(T0 + 1)),
                (5, "Other".to_string(), None)
            ]
        );
        // The next token made takes a new id (sqlite_sequence follows the replayed ids).
        let next: i64 = with_connection(&a.db, |c| {
            c.query_row(
                "SELECT seq FROM sqlite_sequence WHERE name = 'mcp_tokens'",
                [],
                |r| r.get(0),
            )
            .unwrap()
        });
        assert_eq!(next, 5);
    }

    #[test]
    fn revoke_all_logs_one_entry_per_token() {
        let a = access();
        let created = |id: i64| {
            json!({"id": id, "name": format!("t{id}"), "account_id": 1, "account_stamp": "s",
                   "token_hash": format!("hash{id}"), "created_at_ms": T0})
        };
        for id in 1..=3 {
            a.replay(&entry(id + 1, "created", created(id))).unwrap();
        }
        assert_eq!(a.revoke_all("restore").unwrap(), 3);
        assert!(
            token_rows(&a)
                .iter()
                .all(|(_, _, revoked)| revoked.is_some())
        );
        assert_eq!(a.revoke_all("restore").unwrap(), 0);
    }
}
