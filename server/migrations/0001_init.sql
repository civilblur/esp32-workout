CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE records (id TEXT PRIMARY KEY, kind TEXT NOT NULL, changed_at_ms INTEGER NOT NULL,
  approx INTEGER NOT NULL, writer TEXT NOT NULL, seq INTEGER, hidden INTEGER NOT NULL, data TEXT NOT NULL,
  change_no INTEGER NOT NULL UNIQUE, received_at_ms INTEGER NOT NULL);
CREATE INDEX records_kind ON records(kind);
CREATE TABLE accounts (id INTEGER PRIMARY KEY, username TEXT NOT NULL UNIQUE, password_hash TEXT NOT NULL,
  created_at_ms INTEGER NOT NULL);
CREATE TABLE web_sessions (token_hash TEXT PRIMARY KEY,
  account_id INTEGER NOT NULL REFERENCES accounts(id) ON DELETE CASCADE, expires_at_ms INTEGER NOT NULL);
CREATE TABLE devices (id INTEGER PRIMARY KEY, name TEXT NOT NULL, token_hash TEXT NOT NULL UNIQUE,
  created_at_ms INTEGER NOT NULL, last_seen_ms INTEGER, revoked_at_ms INTEGER);
CREATE TABLE ha_options (id INTEGER PRIMARY KEY CHECK (id = 1), body TEXT NOT NULL, updated_at_ms INTEGER NOT NULL);
