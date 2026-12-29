//! The sealed credential (GLOSSARY "Credential check"): what authorised a request, checked again by the owner inside
//! its lock. Only slices implement it (`sealed` is visible inside the crate until the legacy extractors have moved,
//! then only inside `crate::slices`).

use super::StoreError;
use rusqlite::Connection;

pub(crate) mod sealed {
    pub trait Sealed {}
}

/// A read-only look at the locked store, for a credential check (and an `edit` plan's reads).
pub struct Reader<'a> {
    c: &'a Connection,
}

impl<'a> Reader<'a> {
    /// `pub(crate)` while handlers outside the slices still check a credential under their own lock (until plan 1
    /// Task 10).
    pub(crate) fn new(c: &'a Connection) -> Reader<'a> {
        Reader { c }
    }

    /// The connection; `pub(crate)` while the legacy extractors in `src/auth.rs` check sessions with it.
    pub(crate) fn conn(&self) -> &Connection {
        self.c
    }
}

/// A web session, a device or (plan 2) an MCP token: made only by its slice's `authenticate`.
pub trait Credential: sealed::Sealed + Send + Sync {
    /// True while what authorised the request still exists (and, for a web session, has not expired at `now_ms`).
    fn is_live(&self, r: &Reader<'_>, now_ms: i64) -> Result<bool, StoreError>;
    /// `web:<account_id>`, `device:<id>`, `mcp:<token_id>`, `web-session:<first 16 hex of the hash>`.
    fn id_scope(&self) -> String;
}
