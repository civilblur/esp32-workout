# server

The sync server and graphs page: one Docker container on the home network. Plan 2 in progress: crate, store and health exist.

Rust (owner, 2026-12-24): axum, serde, rusqlite (SQLite bundled); the web app in React + TypeScript (owner, 2026-12-24), embedded in the
binary. Design spec → "Server".

| Folder | What |
| --- | --- |
| `src/` | The `workoutd` crate: `main.rs` (entry) |
| `src/api/` | HTTP handlers: `POST /api/v1/sync`, `GET /api/v1/changes`, the stats endpoints |
| `src/store/` | SQLite access |
| `src/stats/` | The queries behind the graphs |
| `migrations/` | SQL schema migrations |
| `web/` | The web app (React + TypeScript, Vite; built with the `new-component-framework` skill) |

`Dockerfile` and `compose.yaml` come in Task 9.

## Test

```
cd server
cargo test --locked
cargo clippy --locked --all-targets -- -D warnings
```

Host builds use the normal cargo registry with `--locked` (R2): `vendor/` is not needed. `tools/vendor.sh` makes the
git-ignored `vendor/` for the offline Docker build (R1); rerun it after adding a dependency. The toolchain is the
Homebrew `rustc`/`cargo` 1.100.1 with `rust-version = "1.100"`, no `rust-toolchain.toml` (R3).
