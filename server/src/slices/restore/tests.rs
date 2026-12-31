//! The restore's unit tests: a populated data folder in a temp dir, a copy, more changes, a restore.

use super::*;
use crate::clock::FixedClock;
use crate::protocol::{PushRequest, Record, WebWrite, WebWriteRequest};
use crate::slices::db::test_support::TestWho;
use crate::slices::db::{ServerLock, Store};
use serde_json::json;

const T0: i64 = 1_798_106_400_000;
const DAY: &str = "2026-12-24";
const DEVICE: &str = "dddddddddddddddddddddddddddddddd";

fn id(n: u32) -> String {
    format!("{n:032x}")
}

/// A data folder with a server's store, its owners, and helpers to change things.
struct Live {
    dir: PathBuf,
    db: Arc<Store>,
    records: Records,
    accounts: Accounts,
    mcp: McpAccess,
}

impl Live {
    fn new(name: &str) -> Live {
        let dir = std::env::temp_dir().join(format!(
            "workoutd-restore-{name}-{}-{}",
            std::process::id(),
            crate::ids::random_hex(4)
        ));
        std::fs::create_dir_all(&dir).unwrap();
        Live::open(dir)
    }

    fn open(dir: PathBuf) -> Live {
        let db = Arc::new(
            Store::open_for_server(
                &dir.join(DB_FILE),
                &dir.join(BACKUP_DIR),
                &dir.join(CHANGES_DIR),
                DAY,
            )
            .unwrap(),
        );
        let clock = Arc::new(FixedClock::new(T0));
        let streams = Arc::new(Streams::new(db.clone(), clock.clone()));
        Live {
            records: Records::new(db.clone(), clock.clone()).unwrap(),
            accounts: Accounts::new(db.clone(), clock.clone(), streams, Some("t".repeat(16)))
                .unwrap(),
            mcp: McpAccess::new(db.clone(), clock),
            db,
            dir,
        }
    }

    /// A board's set `n`.
    fn push(&self, n: u32) {
        let r = Record {
            id: id(n),
            kind: "set".into(),
            changed_at_ms: T0 + i64::from(n),
            approx: false,
            writer: DEVICE.into(),
            seq: Some(i64::from(n)),
            hidden: false,
            data: json!({"reps": n, "weight_g": 1000}),
        };
        self.records
            .push(&PushRequest {
                writer: DEVICE.into(),
                sent_at_ms: T0,
                records: vec![r],
            })
            .unwrap();
    }

    /// A web edit of exercise `n` (server-written).
    fn web(&self, n: u32, name: &str) {
        let base = self.records.get(&id(n)).unwrap().map_or(0, |s| s.change_no);
        let w = WebWrite {
            id: id(n),
            kind: "exercise".into(),
            hidden: false,
            data: json!({"name": name}),
            base_change_no: base,
        };
        self.records
            .write_web(&WebWriteRequest { records: vec![w] }, &TestWho::live())
            .unwrap();
    }

    fn has(&self, n: u32) -> bool {
        self.records.get(&id(n)).unwrap().is_some()
    }

    fn name(&self, n: u32) -> Option<String> {
        self.records
            .get(&id(n))
            .unwrap()
            .and_then(|r| r.record.data["name"].as_str().map(str::to_string))
    }

    fn backup(&self) -> String {
        crate::slices::db::backup::backup_once(&self.db, &self.dir.join(BACKUP_DIR), DAY).unwrap();
        DAY.to_string()
    }

    /// Stops the server: every handle dropped, the lock free.
    fn stop(self) -> PathBuf {
        self.dir
    }
}

fn req(dir: &Path, copy: &str, mode: Mode) -> RestoreRequest {
    RestoreRequest {
        data_dir: dir.to_path_buf(),
        copy: copy.into(),
        mode,
        accept_partial: false,
        now_ms: T0 + 3_600_000,
    }
}

fn restore(r: RestoreRequest) -> Result<RestoreReport, RestoreError> {
    let l = lock(&r.data_dir).unwrap();
    run(r, &l)
}

fn sha(path: &Path) -> String {
    crate::ids::sha256_hex(std::fs::read(path).unwrap())
}

#[test]
fn a_running_server_is_refused() {
    let live = Live::new("running");
    let held = ServerLock::take(&live.dir).unwrap();
    let Err(r) = lock(&live.dir) else {
        panic!("taken twice")
    };
    assert!(
        r.0.contains("the server is running: stop it first"),
        "{}",
        r.0
    );
    drop(held);
}

#[test]
fn an_uncovered_copy_needs_no_replay() {
    let live = Live::new("uncovered");
    live.push(1);
    let copy = live.backup();
    let dir = live.stop();
    // The log is lost: the next start begins a new one, which does not cover the copy.
    std::fs::remove_dir_all(dir.join(CHANGES_DIR)).unwrap();
    let live = Live::open(dir);
    live.push(2);
    let dir = live.stop();
    let Err(RestoreError::Refused(r)) = restore(req(&dir, &copy, Mode::Default)) else {
        panic!("not refused")
    };
    assert!(r.0.contains("run again with --no-replay"), "{}", r.0);
    let report = restore(req(&dir, &copy, Mode::NoReplay)).unwrap();
    assert!(!report.covered);
    assert!(report.new_log);
    let live = Live::open(dir);
    assert!(live.has(1));
    assert!(!live.has(2));
}

#[test]
fn restore_after_a_crash_does_not_replay_the_uncommitted_tail() {
    let live = Live::new("crash");
    let copy = live.backup();
    live.push(1);
    // An entry written to the log whose commit never happened (a crash), and no start since.
    let uncommitted = {
        let mut l = live.db.lock();
        let log = l.log_mut().unwrap();
        let body = json!({"records": [{"id": id(9), "kind": "set", "changed_at_ms": T0, "approx": false,
            "writer": DEVICE, "seq": 9, "hidden": false, "data": {"reps": 9}}]});
        let change = crate::slices::db::Change {
            owner: Owner::Records,
            kind: "versions",
            by: "test".into(),
            body,
        };
        log.append(T0, &[change]).unwrap()[0]
    };
    let dir = live.stop();
    let report = restore(req(&dir, &copy, Mode::Default)).unwrap();
    assert_eq!(report.replayed.get(&Owner::Records), Some(&1));
    let live = Live::open(dir);
    assert!(live.has(1));
    assert!(!live.has(9));
    let voided = crate::slices::db::test_support::logged(&live.db)
        .into_iter()
        .any(|e| {
            e.kind == "void"
                && e.body["from"].as_i64() <= Some(uncommitted)
                && e.body["to"].as_i64() >= Some(uncommitted)
        });
    assert!(voided);
}

#[test]
fn an_unreadable_live_database_replays_the_tail_and_says_so() {
    let live = Live::new("unreadable");
    let copy = live.backup();
    live.push(1);
    let dir = live.stop();
    std::fs::write(dir.join(DB_FILE), vec![0x42u8; 8192]).unwrap();
    let report = restore(req(&dir, &copy, Mode::Default)).unwrap();
    assert!(report.live_unreadable);
    assert!(matches!(report.safety, SafetyCopy::Damaged(_)));
    assert!(Live::open(dir).has(1));
}

#[test]
fn an_unreadable_live_database_names_the_log_it_replayed() {
    let live = Live::new("names");
    let copy = live.backup();
    let log_id = live.db.log_id().unwrap();
    live.push(1);
    let dir = live.stop();
    std::fs::write(dir.join(DB_FILE), vec![0x42u8; 8192]).unwrap();
    let report = restore(req(&dir, &copy, Mode::Default)).unwrap();
    assert_eq!(report.log_replayed.as_deref(), Some(log_id.as_str()));
}

/// Rewrites the body of entry `n` in the log so it cannot be replayed.
fn break_entry(dir: &Path, n: i64) {
    for log in std::fs::read_dir(dir.join(CHANGES_DIR)).unwrap() {
        for f in std::fs::read_dir(log.unwrap().path()).unwrap() {
            let path = f.unwrap().path();
            if path.extension().is_none_or(|x| x != "jsonl") {
                continue;
            }
            let text = std::fs::read_to_string(&path).unwrap();
            let out: Vec<String> = text
                .lines()
                .map(|l| {
                    let mut e: LoggedChange = serde_json::from_str(l).unwrap();
                    if e.n == n {
                        e.body = json!({"records": 5});
                    }
                    serde_json::to_string(&e).unwrap()
                })
                .collect();
            std::fs::write(&path, out.join("\n") + "\n").unwrap();
        }
    }
}

fn last_n(live: &Live) -> i64 {
    crate::slices::db::test_support::logged(&live.db)
        .last()
        .unwrap()
        .n
}

#[test]
fn a_failed_entry_stops_the_swap() {
    let live = Live::new("failed");
    let copy = live.backup();
    live.push(1);
    let broken = last_n(&live);
    live.push(2);
    let dir = live.stop();
    break_entry(&dir, broken);
    let before = sha(&dir.join(DB_FILE));
    let Err(RestoreError::BeforeSwap { failed, .. }) = restore(req(&dir, &copy, Mode::Default))
    else {
        panic!("swapped")
    };
    assert_eq!(failed.len(), 1);
    assert_eq!((failed[0].0, failed[0].1), (broken, Owner::Records));
    assert_eq!(sha(&dir.join(DB_FILE)), before);
    assert!(!dir.join(format!("{DB_FILE}.restore")).exists());
}

#[test]
fn accept_partial_swaps_and_lists_it() {
    let live = Live::new("partial");
    let copy = live.backup();
    live.push(1);
    let broken = last_n(&live);
    live.push(2);
    let dir = live.stop();
    break_entry(&dir, broken);
    let mut r = req(&dir, &copy, Mode::Default);
    r.accept_partial = true;
    let report = restore(r).unwrap();
    assert_eq!(report.failed.len(), 1);
    assert_eq!(report.failed[0].0, broken);
    let live = Live::open(dir);
    assert!(!live.has(1));
    assert!(live.has(2));
}

#[test]
fn a_failure_before_the_swap_changes_nothing() {
    use std::os::unix::fs::PermissionsExt;
    let live = Live::new("readonly");
    let copy = live.backup();
    live.push(1);
    let dir = live.stop();
    let before = sha(&dir.join(DB_FILE));
    AFTER_SAFETY_COPY.with(|h| {
        *h.borrow_mut() = Some(Box::new(|d: &Path| {
            std::fs::set_permissions(d, std::fs::Permissions::from_mode(0o500)).unwrap();
        }))
    });
    let out = restore(req(&dir, &copy, Mode::Default));
    AFTER_SAFETY_COPY.with(|h| *h.borrow_mut() = None);
    std::fs::set_permissions(&dir, std::fs::Permissions::from_mode(0o700)).unwrap();
    assert!(
        matches!(out, Err(RestoreError::BeforeSwap { .. })),
        "{out:?}"
    );
    assert_eq!(sha(&dir.join(DB_FILE)), before);
    assert!(Live::open(dir).has(1));
}

#[test]
fn no_replay_starts_a_new_log() {
    let live = Live::new("newlog");
    live.web(2, "Row");
    let copy = live.backup();
    let old = live.db.log_id().unwrap();
    live.push(1);
    live.web(2, "Row edited");
    live.web(3, "Cable row");
    let dir = live.stop();
    let report = restore(req(&dir, &copy, Mode::NoReplay)).unwrap();
    assert!(report.covered);
    assert!(report.new_log);
    assert_eq!(report.not_replayed_server_edits, 1);
    let live = Live::open(dir);
    assert_ne!(live.db.log_id().unwrap(), old);
    assert!(live.has(1), "a board's set is kept");
    assert_eq!(
        live.name(2).as_deref(),
        Some("Row"),
        "a web edit of an exercise is not"
    );
    assert_eq!(
        live.name(3).as_deref(),
        Some("Cable row"),
        "an exercise the web made comes back (a set may name it)"
    );
}

#[test]
fn no_replay_makes_an_after_restore_copy_covered_by_the_new_log() {
    let live = Live::new("after");
    let copy = live.backup();
    live.push(1);
    let dir = live.stop();
    restore(req(&dir, &copy, Mode::NoReplay)).unwrap();
    let after: Vec<String> = std::fs::read_dir(dir.join(BACKUP_DIR))
        .unwrap()
        .map(|e| e.unwrap().file_name().into_string().unwrap())
        .filter(|n| n.starts_with("workout-after-restore-"))
        .collect();
    assert_eq!(after.len(), 1);
    let live = Live::open(dir.clone());
    let log_id = live.db.log_id().unwrap();
    let reader = LogReader::open_current(&dir.join(CHANGES_DIR), &log_id).unwrap();
    let place = place_of_copy(&dir.join(BACKUP_DIR).join(&after[0]), &reader)
        .unwrap()
        .unwrap();
    assert!(matches!(reader.covers(&place), Coverage::Covered { .. }));
}

#[test]
fn a_copy_without_a_writer_gets_the_logs() {
    let live = Live::new("writer");
    let copy = live.backup();
    let log_id = live.db.log_id().unwrap();
    let dir = live.stop();
    let path = dir.join(BACKUP_DIR).join(format!("workout-{copy}.db"));
    crate::slices::db::test_support::remove_server_writer(&path);
    restore(req(&dir, &copy, Mode::Default)).unwrap();
    let reader = LogReader::open_current(&dir.join(CHANGES_DIR), &log_id).unwrap();
    let live = Live::open(dir);
    assert_eq!(live.db.server_writer().unwrap(), reader.server_writer());
}

#[tokio::test]
async fn uncovered_no_replay_revokes_every_mcp_token() {
    let live = Live::new("tokens");
    let opened = live
        .accounts
        .setup("owner".into(), "secret1".into(), Some("t".repeat(16)), None)
        .await
        .unwrap();
    let who = live.accounts.authenticate(&opened.token).unwrap().unwrap();
    live.mcp.create(&who, "Claude").unwrap();
    let copy = live.backup();
    let dir = live.stop();
    std::fs::remove_dir_all(dir.join(CHANGES_DIR)).unwrap();
    drop(Live::open(dir.clone()));
    let report = restore(req(&dir, &copy, Mode::NoReplay)).unwrap();
    assert!(!report.covered);
    assert!(report.mcp_tokens.is_empty());
    let live = Live::open(dir);
    assert!(live.mcp.list().unwrap().is_empty());
    assert_eq!(live.accounts.list().unwrap(), ["owner"]);
}

#[test]
fn the_safety_copy_restores_back() {
    let live = Live::new("back");
    let copy = live.backup();
    live.push(1);
    live.web(2, "Row");
    let digest = crate::slices::db::backup::store_digest(&live.db).unwrap();
    let dir = live.stop();
    let report = restore(req(&dir, &copy, Mode::Default)).unwrap();
    let SafetyCopy::Copy(safety) = report.safety else {
        panic!("damaged")
    };
    let name = safety.file_name().unwrap().to_str().unwrap().to_string();
    let mut r = req(&dir, &name, Mode::Default);
    r.now_ms += 1000;
    restore(r).unwrap();
    let live = Live::open(dir);
    assert_eq!(
        crate::slices::db::backup::store_digest(&live.db).unwrap(),
        digest
    );
}

/// Drops the last `k` lines of the newest day file of every log (a truncated tail).
fn truncate_log(dir: &Path, k: usize) {
    for log in std::fs::read_dir(dir.join(CHANGES_DIR)).unwrap() {
        let mut files: Vec<PathBuf> = std::fs::read_dir(log.unwrap().path())
            .unwrap()
            .map(|f| f.unwrap().path())
            .filter(|p| p.extension().is_some_and(|x| x == "jsonl"))
            .collect();
        files.sort();
        let newest = files.last().unwrap();
        let text = std::fs::read_to_string(newest).unwrap();
        let lines: Vec<&str> = text.lines().collect();
        let keep = &lines[..lines.len() - k];
        std::fs::write(newest, keep.join("\n") + "\n").unwrap();
    }
}

#[tokio::test]
async fn a_log_missing_its_committed_tail_does_not_cover() {
    let live = Live::new("tail");
    let opened = live
        .accounts
        .setup("owner".into(), "secret1".into(), Some("t".repeat(16)), None)
        .await
        .unwrap();
    let who = live.accounts.authenticate(&opened.token).unwrap().unwrap();
    live.mcp.create(&who, "Claude").unwrap();
    let copy = live.backup();
    live.push(1);
    live.push(2);
    let dir = live.stop();
    // The two pushes are committed, but their lines are gone from the log.
    truncate_log(&dir, 2);
    let Err(RestoreError::Refused(r)) = restore(req(&dir, &copy, Mode::Default)) else {
        panic!("not refused")
    };
    assert!(r.0.contains("--no-replay"), "{}", r.0);
    let report = restore(req(&dir, &copy, Mode::NoReplay)).unwrap();
    assert!(!report.covered);
    assert!(
        report.mcp_tokens.is_empty(),
        "the uncovered path revokes every token"
    );
}

#[test]
fn an_unreadable_live_database_with_a_newer_log_does_not_cover_an_older_copy() {
    let live = Live::new("newerlog");
    live.push(1);
    let copy = live.backup();
    let dir = live.stop();
    // A restore without replay starts a newer log (at the real time: the first log started at it); then the live
    // database is damaged.
    let mut first = req(&dir, &copy, Mode::NoReplay);
    first.now_ms = crate::clock::Clock::now_ms(&crate::clock::SystemClock) + 1000;
    restore(first).unwrap();
    let live = Live::open(dir);
    live.push(2);
    let dir = live.stop();
    std::fs::write(dir.join(DB_FILE), vec![0x42u8; 8192]).unwrap();
    let mut r = req(&dir, &copy, Mode::Default);
    r.now_ms = crate::clock::Clock::now_ms(&crate::clock::SystemClock) + 10_000;
    let Err(RestoreError::Refused(refusal)) = restore(r) else {
        panic!("not refused")
    };
    assert!(refusal.0.contains("--no-replay"), "{}", refusal.0);
}

#[test]
fn no_replay_takes_the_writer_from_the_copy_when_the_log_has_none() {
    let live = Live::new("nowriter");
    live.web(2, "Row");
    let copy = live.backup();
    live.push(1);
    live.web(2, "Row edited");
    let dir = live.stop();
    // The log's `started` entry (and with it the log's writer) is pruned away.
    for log in std::fs::read_dir(dir.join(CHANGES_DIR)).unwrap() {
        for f in std::fs::read_dir(log.unwrap().path()).unwrap() {
            let path = f.unwrap().path();
            if path.extension().is_none_or(|x| x != "jsonl") {
                continue;
            }
            let text = std::fs::read_to_string(&path).unwrap();
            let kept: Vec<&str> = text
                .lines()
                .filter(|l| !l.contains("\"started\""))
                .collect();
            std::fs::write(&path, kept.join("\n") + "\n").unwrap();
        }
    }
    let report = restore(req(&dir, &copy, Mode::NoReplay)).unwrap();
    assert_eq!(report.not_replayed_server_edits, 1);
    let live = Live::open(dir);
    assert!(live.has(1));
    assert_eq!(
        live.name(2).as_deref(),
        Some("Row"),
        "the web edit is still told apart"
    );
}

#[test]
fn no_replay_without_any_writer_is_refused() {
    let live = Live::new("nowriterall");
    let copy = live.backup();
    live.push(1);
    let dir = live.stop();
    crate::slices::db::test_support::remove_server_writer(
        &dir.join(BACKUP_DIR).join(format!("workout-{copy}.db")),
    );
    crate::slices::db::test_support::remove_server_writer(&dir.join(DB_FILE));
    for log in std::fs::read_dir(dir.join(CHANGES_DIR)).unwrap() {
        for f in std::fs::read_dir(log.unwrap().path()).unwrap() {
            let path = f.unwrap().path();
            if path.extension().is_none_or(|x| x != "jsonl") {
                continue;
            }
            let text = std::fs::read_to_string(&path).unwrap();
            let kept: Vec<&str> = text
                .lines()
                .filter(|l| !l.contains("\"started\""))
                .collect();
            std::fs::write(&path, kept.join("\n") + "\n").unwrap();
        }
    }
    let Err(RestoreError::Refused(r)) = restore(req(&dir, &copy, Mode::NoReplay)) else {
        panic!("not refused")
    };
    assert!(r.0.contains("server writer"), "{}", r.0);
}

/// Removes the `started` line of log `log_id` (its day file pruned away).
fn drop_started(dir: &Path, log_id: &str) {
    for f in std::fs::read_dir(dir.join(CHANGES_DIR).join(log_id)).unwrap() {
        let path = f.unwrap().path();
        if path.extension().is_none_or(|x| x != "jsonl") {
            continue;
        }
        let text = std::fs::read_to_string(&path).unwrap();
        let kept: Vec<&str> = text
            .lines()
            .filter(|l| !l.contains("\"started\""))
            .collect();
        std::fs::write(&path, kept.join("\n") + "\n").unwrap();
    }
}

#[test]
fn a_newer_log_without_its_started_entry_is_still_the_newest() {
    let live = Live::new("newerpruned");
    live.push(1);
    let copy = live.backup();
    let dir = live.stop();
    let mut first = req(&dir, &copy, Mode::NoReplay);
    first.now_ms = crate::clock::Clock::now_ms(&crate::clock::SystemClock) + 1000;
    restore(first).unwrap();
    let live = Live::open(dir);
    let newer = live.db.log_id().unwrap();
    live.push(2);
    let dir = live.stop();
    drop_started(&dir, &newer);
    std::fs::write(dir.join(DB_FILE), vec![0x42u8; 8192]).unwrap();
    let mut r = req(&dir, &copy, Mode::Default);
    r.now_ms = crate::clock::Clock::now_ms(&crate::clock::SystemClock) + 10_000;
    let Err(RestoreError::Refused(refusal)) = restore(r) else {
        panic!("the older log was taken as the newest")
    };
    assert!(refusal.0.contains("--no-replay"), "{}", refusal.0);
}

#[tokio::test]
async fn an_unreadable_log_folder_makes_the_copy_uncovered() {
    let live = Live::new("badfolder");
    let opened = live
        .accounts
        .setup("owner".into(), "secret1".into(), Some("t".repeat(16)), None)
        .await
        .unwrap();
    let who = live.accounts.authenticate(&opened.token).unwrap().unwrap();
    live.mcp.create(&who, "Claude").unwrap();
    let copy = live.backup();
    let dir = live.stop();
    let other = dir
        .join(CHANGES_DIR)
        .join("ffffffffffffffffffffffffffffffff");
    std::fs::create_dir_all(&other).unwrap();
    std::fs::write(other.join("2026-12-24.jsonl"), "not json\n").unwrap();
    std::fs::write(dir.join(DB_FILE), vec![0x42u8; 8192]).unwrap();
    assert!(matches!(
        restore(req(&dir, &copy, Mode::Default)),
        Err(RestoreError::Refused(_))
    ));
    // --no-replay goes ahead: its new log is numbered past that folder and names it.
    let report = restore(req(&dir, &copy, Mode::NoReplay)).unwrap();
    assert!(!report.covered);
    assert!(report.mcp_tokens.is_empty());
    let new_log = files::live_place(&dir.join(DB_FILE))
        .unwrap()
        .unwrap()
        .log_id;
    let started =
        &crate::slices::db::change_log::read_dir_entries(&dir.join(CHANGES_DIR).join(&new_log))
            .unwrap()[0];
    assert_eq!(
        started.body["unreadable"],
        serde_json::json!(["ffffffffffffffffffffffffffffffff"])
    );
    // A restore of an unreadable live database beside it still refuses.
    std::fs::write(dir.join(DB_FILE), vec![0x42u8; 8192]).unwrap();
    assert!(matches!(
        restore(req(&dir, &copy, Mode::Default)),
        Err(RestoreError::Refused(_))
    ));
}

#[test]
fn a_failed_sync_after_the_rename_is_a_done_restore_and_keeps_its_new_log() {
    let live = Live::new("notsynced");
    let copy = live.backup();
    live.push(1);
    let dir = live.stop();
    files::FAIL_SYNC_AFTER_RENAME.with(|f| f.set(true));
    let report = restore(req(&dir, &copy, Mode::NoReplay)).unwrap();
    assert!(
        matches!(report.swapped, Swapped::NotSynced(_)),
        "{:?}",
        report.swapped
    );
    assert!(report.new_log);
    // The live database names the new log, and its folder is there.
    let log = files::live_place(&dir.join(DB_FILE))
        .unwrap()
        .unwrap()
        .log_id;
    assert!(dir.join(CHANGES_DIR).join(&log).is_dir());
    assert!(Live::open(dir).has(1));
}

#[test]
fn an_uncovered_restore_counts_the_records_it_leaves_out_by_id() {
    let live = Live::new("leftout");
    live.web(2, "Row");
    let copy = live.backup();
    let log = live.db.log_id().unwrap();
    live.web(2, "Row edited");
    live.web(3, "Cable row");
    live.push(1);
    let dir = live.stop();
    // The log is gone: the copy is not covered.
    std::fs::remove_dir_all(dir.join(CHANGES_DIR).join(&log)).unwrap();
    let report = restore(req(&dir, &copy, Mode::NoReplay)).unwrap();
    assert!(!report.covered);
    assert_eq!(
        report.records_left_out,
        Some(3),
        "2 edited, 3 made, 1 pushed"
    );
}
