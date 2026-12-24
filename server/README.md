# server

The sync server and graphs page: one Docker container on the home network. Not built yet.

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

`Cargo.toml`, `Dockerfile` and `compose.yaml` come with the first code.
