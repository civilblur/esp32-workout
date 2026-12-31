//! The replay proof (spec "Enforcement" 4): every write entry point once on a server with a log, a backup, all of
//! them again, then a restore of that backup brings back exactly the state before the restore.

mod common;

use common::{T0, TestApp, W_DEV, cookie_pair};
use serde_json::{Value, json};
use std::path::Path;
use workoutd::protocol::{PushRequest, Record, WebWrite, WebWriteRequest};
use workoutd::slices::accounts::WebSession;
use workoutd::slices::accounts::seams::web_session;
use workoutd::slices::db::backup::{Backup, backup_if_changed, backup_once};
use workoutd::slices::db::seams::{digest, with_connection};
use workoutd::slices::restore::{self, Mode, RestoreRequest};

const DAY: &str = "2026-12-24";
/// A seeded exercise (protocol/seed.json).
const SEED_EXERCISE: &str = "3dc2b587efdd71d81810a42c910d4fd0";
const JPEG_A: &[u8] = &[0xFF, 0xD8, 0xFF, 0x01, 0xFF, 0xD9];
const JPEG_B: &[u8] = &[0xFF, 0xD8, 0xFF, 0x02, 0xFF, 0xD9];

fn token_of(cookie: &str) -> String {
    cookie.trim_start_matches("sibyl_session=").to_string()
}

/// Every table but the bookkeeping (`web_sessions`, `change_log_state`, the `db_id`, last-seen and last-used times,
/// the HA options' time), each row as text, in rowid order.
fn snapshot(app: &TestApp) -> Vec<(String, Vec<String>)> {
    with_connection(&app.state.slices.db, |c| {
        let tables: Vec<String> = c
            .prepare(
                "SELECT name FROM sqlite_schema WHERE type = 'table' AND name NOT LIKE 'sqlite_%' \
                 AND name NOT IN ('web_sessions', 'change_log_state') ORDER BY name",
            )
            .unwrap()
            .query_map([], |r| r.get(0))
            .unwrap()
            .map(|r| r.unwrap())
            .collect();
        tables
            .into_iter()
            .map(|t| {
                let mut st = c
                    .prepare(&format!("SELECT * FROM {t} ORDER BY rowid"))
                    .unwrap();
                let names: Vec<String> = st.column_names().iter().map(|n| n.to_string()).collect();
                let skip = |col: &str| {
                    matches!(
                        (t.as_str(), col),
                        ("devices", "last_seen_ms")
                            | ("mcp_tokens", "last_used_ms")
                            | ("ha_options", "updated_at_ms")
                    )
                };
                let rows: Vec<String> = st
                    .query_map([], |r| {
                        let mut row = Vec::new();
                        for (i, n) in names.iter().enumerate() {
                            if skip(n) {
                                continue;
                            }
                            let v: rusqlite::types::Value = r.get(i)?;
                            row.push(format!("{n}={v:?}"));
                        }
                        Ok(row.join(" "))
                    })
                    .unwrap()
                    .map(|r| r.unwrap())
                    .filter(|row| !row.contains("key=Text(\"db_id\")"))
                    .collect();
                (t, rows)
            })
            .collect()
    })
}

fn push(app: &TestApp, n: i64) {
    let r = Record {
        id: format!("{n:032x}"),
        kind: "set".into(),
        changed_at_ms: T0 + n,
        approx: false,
        writer: W_DEV.into(),
        seq: Some(n),
        hidden: false,
        data: json!({"reps": n, "weight_g": 20_000, "exercise_id": SEED_EXERCISE}),
    };
    app.state
        .slices
        .records
        .push(&PushRequest {
            writer: W_DEV.into(),
            sent_at_ms: T0,
            records: vec![r],
        })
        .unwrap();
}

fn web_edit(app: &TestApp, who: &WebSession, id: &str, name: &str) {
    let base = app
        .state
        .slices
        .records
        .get(id)
        .unwrap()
        .map_or(0, |s| s.change_no);
    let w = WebWrite {
        id: id.into(),
        kind: "exercise".into(),
        hidden: false,
        data: json!({"name": name}),
        base_change_no: base,
    };
    app.state
        .slices
        .records
        .write_web(&WebWriteRequest { records: vec![w] }, who)
        .unwrap();
}

/// One round of every write entry point; `k` makes the values differ.
async fn every_write(app: &TestApp, who: &WebSession, cookie: &str, k: i64) {
    let s = &app.state.slices;
    push(app, k);
    web_edit(app, who, &format!("{:032x}", 1000 + k), &format!("Web {k}"));
    let t = &s.training;
    let logged = t
        .log_set(
            who,
            serde_json::from_value(
                json!({"request_id": format!("{k:032x}"), "exercise_id": SEED_EXERCISE,
                "weight_g": 40_000 + k, "reps": 5, "day": DAY}),
            )
            .unwrap(),
        )
        .unwrap();
    t.correct_set(
        who,
        serde_json::from_value(
            json!({"request_id": format!("{:032x}", 100 + k), "set_id": logged.set_id,
            "base_change_no": logged.change_no, "weight_g": 41_000 + k, "reps": 6}),
        )
        .unwrap(),
    )
    .unwrap();
    t.save_exercise(
        who,
        serde_json::from_value(
            json!({"request_id": format!("{:032x}", 200 + k), "base_change_no": 0,
            "name": format!("Curl {k}"), "primary": "quads", "equipment": "barbell"}),
        )
        .unwrap(),
    )
    .unwrap();
    s.pictures
        .upload(if k == 1 { JPEG_A } else { JPEG_B }, who)
        .unwrap();
    s.ha.put_device_options(&json!({"light": format!("light.gym{k}")}), T0 + k)
        .unwrap();
    s.mcp_access.create(who, &format!("Claude {k}")).unwrap();
    app.pair_with_cookie(cookie, &format!("board {k}")).await;
}

#[tokio::test]
async fn every_write_comes_back_after_a_restore() {
    let (app, dir) = TestApp::logged();
    let s = &app.state.slices;
    s.records.apply_seed().unwrap();
    let cookie = app.account_cookie().await;
    let who = web_session(&s.accounts, &token_of(&cookie));
    s.accounts
        .create(&who, "guest".into(), "secret1".into())
        .await
        .unwrap();
    every_write(&app, &who, &cookie, 1).await;
    backup_once(&s.db, &dir.join("backup"), DAY).unwrap();

    every_write(&app, &who, &cookie, 2).await;
    let first_board = s.devices.list().unwrap()[0].id;
    s.devices.revoke(&who, first_board).unwrap();
    let first_token = s.mcp_access.list().unwrap()[0].id;
    s.mcp_access.revoke(&who, first_token).unwrap();
    s.accounts.remove(&who, "guest").unwrap();
    s.accounts
        .change_password(&who, "secret1".into(), "secret2".into())
        .await
        .unwrap();

    let before = snapshot(&app);
    let before_digest = digest(&s.db).unwrap();
    drop(app);

    let lock = restore::lock(&dir).unwrap();
    let report = restore::run(
        RestoreRequest {
            data_dir: dir.clone(),
            copy: DAY.into(),
            mode: Mode::Default,
            accept_partial: false,
            now_ms: T0 + 86_400_000,
        },
        &lock,
    )
    .unwrap();
    drop(lock);
    assert!(report.covered);
    assert!(report.failed.is_empty(), "{:?}", report.failed);

    let app = TestApp::logged_in(&dir);
    let s = &app.state.slices;
    let after = snapshot(&app);
    for ((t, a), (_, b)) in before.iter().zip(after.iter()) {
        assert_eq!(a, b, "table {t}");
    }
    assert_eq!(before.len(), after.len());
    assert_eq!(digest(&s.db).unwrap(), before_digest);
    assert_eq!(s.accounts.list().unwrap(), ["owner"]);
    let tokens: Vec<i64> = s.mcp_access.list().unwrap().iter().map(|t| t.id).collect();
    assert!(!tokens.contains(&first_token));
    assert!(
        s.accounts
            .authenticate(&token_of(&cookie))
            .unwrap()
            .is_none()
    );
    let _ = cookie_pair;
}

#[tokio::test]
async fn a_restore_of_todays_copy_keeps_todays_copy() {
    let (app, dir) = TestApp::logged();
    let s = &app.state.slices;
    s.records.apply_seed().unwrap();
    let backups = dir.join("backup");
    let Backup::Written(path) = backup_if_changed(&s.db, &backups, DAY).unwrap() else {
        panic!("not written")
    };
    let sha = |p: &Path| workoutd::ids::sha256_hex(std::fs::read(p).unwrap());
    let good = sha(&path);
    push(&app, 1);
    drop(app);
    let lock = restore::lock(&dir).unwrap();
    restore::run(
        RestoreRequest {
            data_dir: dir.clone(),
            copy: DAY.into(),
            mode: Mode::Default,
            accept_partial: false,
            now_ms: T0 + 60_000,
        },
        &lock,
    )
    .unwrap();
    drop(lock);
    assert_eq!(sha(&path), good);
    // The start after the restore runs a backup: today's copy stays as it was.
    let app = TestApp::logged_in(&dir);
    assert!(matches!(
        backup_if_changed(&app.state.slices.db, &backups, DAY).unwrap(),
        Backup::Kept { .. }
    ));
    assert_eq!(sha(&path), good);
    let _: Option<Value> = None;
}
