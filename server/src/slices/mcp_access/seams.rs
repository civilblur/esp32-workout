//! Test seams of `mcp_access` (spec "Test seams"). Nothing in `src/` uses them (boundary rule 6).

use super::{McpAccess, McpAuth};
use crate::slices::db::{Credential, Reader};

/// The live token's credential, as `/mcp` makes it (panics when the token opens nothing).
pub fn mcp_auth(a: &McpAccess, token: &str) -> McpAuth {
    a.authenticate(token).unwrap().expect("a live MCP token")
}

/// `McpAuth::is_live` as a write's credential check runs it, under the store lock.
pub fn is_live(a: &McpAccess, who: &McpAuth) -> bool {
    who.is_live(&Reader::new(&a.db.lock()), a.clock.now_ms())
        .unwrap()
}

/// The credential's id scope (`mcp:<id>`), from which retry-safe record ids are derived.
pub fn id_scope(who: &McpAuth) -> String {
    who.id_scope()
}
