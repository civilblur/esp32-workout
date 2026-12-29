//! The MCP tools (spec "Tools"). Filled in by plan 2 Task 8.

use super::McpState;
use crate::slices::mcp_access::McpAuth;
use serde_json::{Value, json};

/// Why `tools/call` gave no result.
#[derive(Debug)]
pub enum ToolFault {
    /// No tool of that name: JSON-RPC `-32602`.
    UnknownTool,
}

pub fn list() -> Value {
    json!([])
}

pub fn call(
    _state: &McpState,
    _who: &McpAuth,
    _name: &str,
    _args: Value,
) -> Result<Value, ToolFault> {
    Err(ToolFault::UnknownTool)
}
