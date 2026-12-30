#![allow(dead_code)]
pub mod fake_ha;

use axum::body::Body;
use axum::http::{HeaderMap, Request};
use http_body_util::BodyExt;
use serde_json::Value;
use std::path::PathBuf;
use std::sync::Arc;
use std::sync::atomic::{AtomicI64, AtomicU64, Ordering};
use tower::ServiceExt;
use workoutd::api::{AppState, router};
use workoutd::clock::FixedClock;
use workoutd::slices::db::Store;

/// 2026-12-24T10:00:00Z, a Thursday.
pub const T0: i64 = 1_798_106_400_000;

pub struct TestApp {
    pub state: AppState,
    pub clock: Arc<FixedClock>,
    /// Last `seq` handed out by `log_session`; `changed_at_ms` = T0 + seq.
    pub seq: AtomicI64,
}

pub enum Auth {
    None,
    Bearer(String),
    Cookie(String),
}

pub struct Resp {
    pub status: u16,
    pub json: Value,
    pub text: String,
    pub bytes: Vec<u8>,
    pub headers: HeaderMap,
}

impl TestApp {
    /// A fresh in-memory server with the seed data entered, as on a first start.
    pub fn new() -> TestApp {
        let app = TestApp::unseeded();
        app.state.slices.records.apply_seed().unwrap();
        app
    }

    /// A server on a file database in a temp data folder, with its change log (as `main` opens it); unseeded.
    pub fn logged() -> (TestApp, PathBuf) {
        let dir = temp_dir();
        (TestApp::logged_in(&dir), dir)
    }

    /// `logged()` on an existing data folder (a restart).
    pub fn logged_in(dir: &std::path::Path) -> TestApp {
        let dir = dir.to_path_buf();
        let clock = Arc::new(FixedClock::new(T0));
        let store = Store::open_for_server(
            &dir.join("workout.db"),
            &dir.join("backup"),
            &dir.join("changes"),
            "2026-12-24",
        )
        .unwrap();
        let state = AppState::new(store, clock.clone());
        TestApp {
            state,
            clock,
            seq: AtomicI64::new(0),
        }
    }

    /// Every entry of the change log of a `logged()` server whose data folder is `dir`, voided ones left out.
    pub fn logged_entries(&self, dir: &std::path::Path) -> Vec<workoutd::slices::db::LoggedChange> {
        let log_id: String =
            workoutd::slices::db::seams::with_connection(&self.state.slices.db, |c| {
                c.query_row("SELECT log_id FROM change_log_state", [], |r| r.get(0))
                    .unwrap()
            });
        workoutd::slices::db::change_log::LogReader::open_current(&dir.join("changes"), &log_id)
            .unwrap()
            .after(0)
            .unwrap()
    }

    pub fn unseeded() -> TestApp {
        let clock = Arc::new(FixedClock::new(T0));
        let store = Store::open_in_memory().unwrap();
        let state = AppState::new(store, clock.clone());
        TestApp {
            state,
            clock,
            seq: AtomicI64::new(0),
        }
    }

    /// Logs one session on `day` with the given sets `(exercise id, weight_g, reps)` as writer `W_DEV`,
    /// straight into the store (no HTTP, no token). Returns the session id.
    pub fn log_session(&self, day: &str, sets: &[(&str, i64, i64)]) -> String {
        let session_id = workoutd::ids::random_hex(16);
        let mut records = Vec::new();
        let next = || {
            let n = self.seq.fetch_add(1, Ordering::SeqCst) + 1;
            (n, T0 + n)
        };
        let (n, at) = next();
        records.push(rec(
            "session",
            &session_id,
            at,
            W_DEV,
            n,
            serde_json::json!({"routine_id": null, "variant": null, "started_at_ms": T0, "day": day}),
        ));
        for (i, (exercise, weight_g, reps)) in sets.iter().enumerate() {
            let (n, at) = next();
            records.push(rec(
                "set",
                &workoutd::ids::random_hex(16),
                at,
                W_DEV,
                n,
                serde_json::json!({"session_id": session_id, "exercise_id": exercise,
                    "set_no": i + 1, "weight_g": weight_g, "reps": reps, "logged_at_ms": at}),
            ));
        }
        workoutd::slices::records::seams::apply_versions(&self.state.slices.records, &records)
            .unwrap();
        session_id
    }

    /// The one-time setup token of a server with no account yet.
    pub fn setup_token(&self) -> String {
        workoutd::slices::accounts::seams::setup_token(&self.state.slices.accounts)
            .expect("server has a setup token")
    }

    /// Sets up `owner` / `secret1` and returns the `sibyl_session=…` pair.
    pub async fn account_cookie(&self) -> String {
        let r = self
            .call(
                "POST",
                "/api/v1/setup",
                Some(
                    serde_json::json!({"username": "owner", "password": "secret1",
                    "setup_token": self.setup_token()}),
                ),
                &Auth::None,
            )
            .await;
        assert_eq!(r.status, 201, "{}", r.text);
        cookie_pair(&r.headers)
    }

    /// A web login makes a pairing code, which `/pair` trades for a device token.
    pub async fn device_token(&self, name: &str) -> String {
        let cookie = self.account_cookie().await;
        self.pair_with_cookie(&cookie, name).await
    }

    pub async fn pair_with_cookie(&self, cookie: &str, name: &str) -> String {
        let r = self
            .call(
                "POST",
                "/api/v1/pairing-codes",
                None,
                &Auth::Cookie(cookie.to_string()),
            )
            .await;
        assert_eq!(r.status, 201, "{}", r.text);
        let code = r.json["code"].as_str().unwrap().to_string();
        let r = self
            .call(
                "POST",
                "/api/v1/pair",
                Some(serde_json::json!({"code": code, "name": name})),
                &Auth::None,
            )
            .await;
        assert_eq!(r.status, 201, "{}", r.text);
        r.json["token"].as_str().unwrap().to_string()
    }

    /// A new MCP token named `name`, made with `cookie` through `POST /api/v1/mcp-tokens`: `(id, token)`.
    pub async fn mcp_token(&self, cookie: &str, name: &str) -> (i64, String) {
        let r = self
            .call(
                "POST",
                "/api/v1/mcp-tokens",
                Some(serde_json::json!({ "name": name })),
                &Auth::Cookie(cookie.to_string()),
            )
            .await;
        assert_eq!(r.status, 201, "{}", r.text);
        (
            r.json["id"].as_i64().unwrap(),
            r.json["token"].as_str().unwrap().to_string(),
        )
    }

    pub async fn call(&self, method: &str, path: &str, body: Option<Value>, auth: &Auth) -> Resp {
        match body {
            Some(v) => {
                self.call_raw(
                    method,
                    path,
                    "application/json",
                    serde_json::to_vec(&v).unwrap(),
                    auth,
                )
                .await
            }
            None => self.call_raw(method, path, "", Vec::new(), auth).await,
        }
    }

    /// A JSON call with these headers too (`Host`, say).
    pub async fn call_with_headers(
        &self,
        method: &str,
        path: &str,
        body: Value,
        auth: &Auth,
        headers: &[(&str, &str)],
    ) -> Resp {
        let body = serde_json::to_vec(&body).unwrap();
        self.call_raw_with(method, path, "application/json", body, auth, headers)
            .await
    }

    pub async fn call_raw(
        &self,
        method: &str,
        path: &str,
        content_type: &str,
        body: Vec<u8>,
        auth: &Auth,
    ) -> Resp {
        self.call_raw_with(method, path, content_type, body, auth, &[])
            .await
    }

    pub async fn call_raw_with(
        &self,
        method: &str,
        path: &str,
        content_type: &str,
        body: Vec<u8>,
        auth: &Auth,
        headers: &[(&str, &str)],
    ) -> Resp {
        let mut req = Request::builder().method(method).uri(path);
        for (name, value) in headers {
            req = req.header(*name, *value);
        }
        if !content_type.is_empty() {
            req = req.header("content-type", content_type);
        }
        match auth {
            Auth::None => {}
            Auth::Bearer(t) => req = req.header("authorization", format!("Bearer {t}")),
            Auth::Cookie(t) if t.starts_with("sibyl_session=") => {
                req = req.header("cookie", t.as_str())
            }
            Auth::Cookie(t) => req = req.header("cookie", format!("sibyl_session={t}")),
        }
        let resp = router(self.state.clone())
            .oneshot(req.body(Body::from(body)).unwrap())
            .await
            .unwrap();
        let status = resp.status().as_u16();
        let headers = resp.headers().clone();
        let bytes = resp.into_body().collect().await.unwrap().to_bytes();
        let text = String::from_utf8_lossy(&bytes).into_owned();
        let json = serde_json::from_str(&text).unwrap_or(Value::Null);
        Resp {
            status,
            json,
            text,
            bytes: bytes.to_vec(),
            headers,
        }
    }
}

impl Default for TestApp {
    fn default() -> Self {
        Self::new()
    }
}

/// The records owner over a store a test opened itself, its clock at `T0`.
pub fn records_of(store: &Arc<Store>) -> workoutd::slices::records::Records {
    workoutd::slices::records::Records::new(store.clone(), Arc::new(FixedClock::new(T0))).unwrap()
}

pub fn temp_dir() -> PathBuf {
    static N: AtomicU64 = AtomicU64::new(0);
    let p = std::env::temp_dir().join(format!(
        "workoutd-test-{}-{}-{}",
        std::process::id(),
        N.fetch_add(1, Ordering::SeqCst),
        workoutd::ids::random_hex(4)
    ));
    std::fs::create_dir_all(&p).unwrap();
    p
}

/// A fixture from `protocol/fixtures/`; `name` is relative to that folder (`"records/set.json"`).
pub fn fixture(name: &str) -> Value {
    let path = concat!(env!("CARGO_MANIFEST_DIR"), "/../protocol/fixtures/");
    let text = std::fs::read_to_string(format!("{path}{name}"))
        .unwrap_or_else(|e| panic!("fixture {name}: {e}"));
    serde_json::from_str(&text).unwrap_or_else(|e| panic!("fixture {name}: {e}"))
}

pub const W_A: &str = "a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1a1";
pub const W_B: &str = "b2b2b2b2b2b2b2b2b2b2b2b2b2b2b2b2";
pub const W_DEV: &str = "d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1";

pub fn rec(
    kind: &str,
    id: &str,
    changed_at_ms: i64,
    writer: &str,
    seq: i64,
    data: Value,
) -> workoutd::protocol::Record {
    workoutd::protocol::Record {
        id: id.to_string(),
        kind: kind.to_string(),
        changed_at_ms,
        approx: false,
        writer: writer.to_string(),
        seq: Some(seq),
        hidden: false,
        data,
    }
}

pub fn batch(
    writer: &str,
    records: Vec<workoutd::protocol::Record>,
) -> workoutd::protocol::PushRequest {
    workoutd::protocol::PushRequest {
        writer: writer.to_string(),
        sent_at_ms: T0,
        records,
    }
}

pub fn hex_id(n: u32) -> String {
    format!("{n:032x}")
}

/// The `sibyl_session=…` pair of a Set-Cookie header.
pub fn cookie_pair(headers: &HeaderMap) -> String {
    let c = headers["set-cookie"].to_str().unwrap();
    c.split(';').next().unwrap().to_string()
}

/// Runs `f`, failing the test after 60 s of real time: a guard against a hang, never a race (the tests sequence with
/// channels and `Notify`, so a correct run is done long before). Its watchdog thread ends as soon as `f` does.
pub async fn within<F: std::future::Future>(what: &str, f: F) -> F::Output {
    let (tx, rx) = tokio::sync::oneshot::channel::<()>();
    let (cancel, cancelled) = std::sync::mpsc::channel::<()>();
    std::thread::spawn(move || {
        if let Err(std::sync::mpsc::RecvTimeoutError::Timeout) =
            cancelled.recv_timeout(std::time::Duration::from_secs(60))
        {
            let _ = tx.send(());
        }
    });
    let out = tokio::select! {
        out = f => out,
        _ = rx => panic!("timed out waiting for {what}"),
    };
    drop(cancel);
    out
}

/// Freezes the paused tokio clock for as long as it lives: a running `spawn_blocking` task stops tokio's auto-advance
/// (which would otherwise jump to the next timer whenever the runtime waits on socket I/O to the in-process fake), so
/// time moves only by `tokio::time::advance`. For `#[tokio::test(start_paused = true)]` tests.
pub struct Frozen(Option<std::sync::mpsc::Sender<()>>);

impl Frozen {
    pub fn new() -> Frozen {
        let (tx, rx) = std::sync::mpsc::channel::<()>();
        tokio::task::spawn_blocking(move || {
            let _ = rx.recv();
        });
        Frozen(Some(tx))
    }
}

impl Default for Frozen {
    fn default() -> Self {
        Frozen::new()
    }
}

impl Drop for Frozen {
    fn drop(&mut self) {
        // The blocking task ends, so the runtime can shut down.
        self.0.take();
    }
}

/// Every row of `protocol/README.md` "Endpoints" as `(method, path)`, the path's parameters filled with values the
/// router accepts (`{username}` → `nobody`; `{id}` → `1` under `/devices/` and `/mcp-tokens/`, else 32 × `a`; the sound → `chime/1.wav`)
/// and the query dropped.
pub fn documented_endpoints() -> Vec<(axum::http::Method, String)> {
    let path = concat!(env!("CARGO_MANIFEST_DIR"), "/../protocol/README.md");
    let text = std::fs::read_to_string(path).unwrap();
    let mut out = Vec::new();
    let mut in_table = false;
    for line in text.lines() {
        if line.starts_with("## ") {
            in_table = line.trim() == "## Endpoints";
            continue;
        }
        if !in_table {
            continue;
        }
        let Some(cell) = line.strip_prefix("| `") else {
            continue;
        };
        let Some(end) = cell.find('`') else { continue };
        let words = &cell[..end];
        let Some((method, path)) = words.split_once(' ') else {
            continue;
        };
        if !matches!(method, "GET" | "POST" | "PUT" | "DELETE") {
            continue;
        }
        let path = path.split('?').next().unwrap();
        let path = path
            .replace("{sound}/{seconds}.wav", "chime/1.wav")
            .replace("{username}", "nobody");
        let path =
            if path.starts_with("/api/v1/devices/") || path.starts_with("/api/v1/mcp-tokens/") {
                path.replace("{id}", "1")
            } else {
                path.replace("{id}", &"a".repeat(32))
            };
        out.push((method.parse().unwrap(), path));
    }
    out
}
