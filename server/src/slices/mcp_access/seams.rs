//! Test seams of `mcp_access` (spec "Test seams"). Nothing in `src/` uses them (boundary rule 6).

use super::{McpAccess, McpAuth};

/// The live token's credential, as `/mcp` makes it (panics when the token opens nothing).
pub fn mcp_auth(a: &McpAccess, token: &str) -> McpAuth {
    a.authenticate(token).unwrap().expect("a live MCP token")
}
