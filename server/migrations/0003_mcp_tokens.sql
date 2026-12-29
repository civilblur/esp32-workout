CREATE TABLE mcp_tokens (id INTEGER PRIMARY KEY, name TEXT NOT NULL, token_hash TEXT NOT NULL UNIQUE,
  created_at_ms INTEGER NOT NULL, last_used_ms INTEGER, revoked_at_ms INTEGER);
