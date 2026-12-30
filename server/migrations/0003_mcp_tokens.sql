CREATE TABLE mcp_tokens (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL,
  account_id INTEGER NOT NULL REFERENCES accounts(id) ON DELETE CASCADE, account_stamp TEXT NOT NULL,
  token_hash TEXT NOT NULL UNIQUE, created_at_ms INTEGER NOT NULL, last_used_ms INTEGER, revoked_at_ms INTEGER);
