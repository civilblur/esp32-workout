//! Owner of `mcp_tokens` (spec "Access: the MCP token"): the named, revocable secrets an AI assistant sends to the
//! MCP endpoint. Made and removed from a web session; a token is shown once and only its SHA-256 is stored.

mod model;
pub mod seams;
mod store;

use crate::clock::Clock;
use crate::ids::{random_hex, sha256_hex};
use crate::slices::accounts::WebSession;
use crate::slices::db::{Credential, Reader, Store, StoreError, sealed};
use serde::Serialize;
use std::sync::Arc;

/// Every MCP token starts with this; the rest is 64 lower-case hex characters (32 random bytes).
pub const TOKEN_PREFIX: &str = "sibyl_mcp_";
/// At most this many live tokens.
pub const MAX_TOKENS: usize = 20;

/// A live MCP token, as `authenticate` found it. Only this slice makes one.
#[derive(Debug, Clone)]
pub struct McpAuth {
    token_id: i64,
}

impl McpAuth {
    pub fn token_id(&self) -> i64 {
        self.token_id
    }
}

impl sealed::Sealed for McpAuth {}

impl Credential for McpAuth {
    /// Not removed. A token does not expire.
    fn is_live(&self, r: &Reader<'_>, _now_ms: i64) -> Result<bool, StoreError> {
        store::is_live(r.conn(), self.token_id)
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

/// A live token as Settings lists it (never its text).
#[derive(Debug, Clone, Serialize, PartialEq, Eq)]
pub struct TokenRow {
    pub id: i64,
    pub name: String,
    pub created_at_ms: i64,
    pub last_used_ms: Option<i64>,
}

#[derive(Debug)]
pub enum AccessError {
    /// The name is not 1–64 characters after trimming, or holds a control character.
    BadName,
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
        if !who.is_live(&Reader::new(&conn), now)? {
            return Err(AccessError::Unauthorized);
        }
        if store::count_live(&conn)? >= MAX_TOKENS {
            return Err(AccessError::TooMany);
        }
        let id = store::create(&conn, &name, &sha256_hex(&token), now)?;
        Ok(NewToken {
            id,
            name,
            token,
            created_at_ms: now,
        })
    }

    /// The live tokens, oldest first.
    pub fn list(&self) -> Result<Vec<TokenRow>, StoreError> {
        store::list(&self.db.lock())
    }

    /// False when there is no such token. `who` is checked again under the lock. Removing twice keeps the first time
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
        let Some(token_id) = store::by_hash(&conn, &hash)? else {
            return Ok(None);
        };
        store::touch(&conn, token_id, now)?;
        Ok(Some(McpAuth { token_id }))
    }
}
