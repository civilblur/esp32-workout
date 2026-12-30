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
use crate::slices::db::{Credential, Reader, Store, StoreError, sealed};
use serde::Serialize;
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
        let conn = self.db.lock();
        let r = Reader::new(&conn);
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
        let id = store::create(
            &conn,
            &name,
            who.account_id(),
            &account.stamp,
            &sha256_hex(&token),
            now,
        )?;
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
        let conn = self.db.lock();
        if !who.is_live(&Reader::new(&conn), now)? {
            return Err(AccessError::Unauthorized);
        }
        Ok(store::revoke(&conn, id, now)?)
    }

    /// The live token of a bearer string, if any (anything not of the token's form is none at once); its
    /// `last_used_ms` moves to now.
    pub fn authenticate(&self, bearer: &str) -> Result<Option<McpAuth>, StoreError> {
        if !model::is_mcp_token(bearer) {
            return Ok(None);
        }
        let hash = sha256_hex(bearer);
        let now = self.clock.now_ms();
        let conn = self.db.lock();
        let Some(t) = store::by_hash(&conn, &hash)? else {
            return Ok(None);
        };
        if holder(&Reader::new(&conn), &t)?.is_none() {
            return Ok(None);
        }
        if t.last_used_ms
            .is_none_or(|last| now - last >= LAST_USED_GRAIN_MS)
        {
            store::touch(&conn, t.id, now)?;
        }
        Ok(Some(McpAuth {
            token_id: t.id,
            token_hash: hash,
        }))
    }
}
