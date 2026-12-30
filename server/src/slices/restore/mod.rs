//! The restore (spec "Restore"): a copy from the backup folder put back in place of the live database, and the change
//! log replayed on it through the owners. It owns no table; it writes only through the owners' `replay`.

mod model;

#[cfg(test)]
mod tests;

use crate::clock::FixedClock;
use crate::day::Day;
use crate::slices::accounts::Accounts;
use crate::slices::db::change_log::{
    self, CHANGES_DIR, Coverage, LogReader, Place, newest_log, place_of_copy,
};
use crate::slices::db::files::{self, CopyFacts, Live, Refusal, SafetyCopy, Swapped};
use crate::slices::db::{LockError, LoggedChange, Owner, ServerLock, Store, StoreError};
use crate::slices::devices::{DeviceRow, Devices};
use crate::slices::home_assistant::HaState;
use crate::slices::mcp_access::{McpAccess, TokenRow};
use crate::slices::pictures::Pictures;
use crate::slices::records::Records;
use crate::slices::streams::Streams;
pub use model::Mode;
use serde_json::json;
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::Arc;

/// Entries that could not be replayed: number, owner, error.
pub type Failed = Vec<(i64, Owner, String)>;

#[cfg(test)]
type Hook = Option<Box<dyn Fn(&Path)>>;

/// The live database in the data folder.
pub const DB_FILE: &str = "workout.db";
/// The backup folder in the data folder.
pub const BACKUP_DIR: &str = "backup";

/// A restore to run.
#[derive(Debug, Clone)]
pub struct RestoreRequest {
    pub data_dir: PathBuf,
    /// The copy's name in the backup folder (a day, `before-restore-…`, `pre-v…`, or the file name).
    pub copy: String,
    pub mode: Mode,
    pub accept_partial: bool,
    pub now_ms: i64,
}

/// What a restore did (the summary).
#[derive(Debug)]
pub struct RestoreReport {
    pub copy: String,
    pub safety: SafetyCopy,
    pub db_id: String,
    /// Entries replayed, per owner.
    pub replayed: BTreeMap<Owner, usize>,
    /// Web and MCP record edits since the copy not brought back (`--no-replay`).
    pub not_replayed_server_edits: usize,
    /// Entries that could not be replayed (with `--accept-partial`): number, owner, error.
    pub failed: Failed,
    /// Whether the swap is durable (`NotSynced`: done, but a power cut now could undo it).
    pub swapped: Swapped,
    /// The live database could not be read: every change after the copy was replayed.
    pub live_unreadable: bool,
    /// The live database could be read but had no change log place (from before version 4).
    pub live_no_place: bool,
    /// Not covered: records the replaced database had changed after the copy's newest change (they stay in the
    /// safety copy), when it could be read.
    pub records_left_out: Option<i64>,
    /// The log replayed (re-review R6), if any.
    pub log_replayed: Option<String>,
    pub covered: bool,
    /// A new change log was started (`--no-replay`, an uncovered copy).
    pub new_log: bool,
    /// `workout-after-restore-<stamp>.db` when a new log was started.
    pub after_copy: Option<PathBuf>,
    pub accounts: Vec<String>,
    pub devices: Vec<DeviceRow>,
    pub mcp_tokens: Vec<TokenRow>,
}

/// Why a restore did not happen.
#[derive(Debug)]
pub enum RestoreError {
    /// Refused before anything changed (exit 1).
    Refused(Refusal),
    /// Failed before the swap: nothing changed (exit 2).
    BeforeSwap { error: String, failed: Failed },
}

#[cfg(test)]
thread_local! {
    /// Runs right after the safety copy (a test makes the data folder read-only there).
    pub(super) static AFTER_SAFETY_COPY: std::cell::RefCell<Hook> =
        std::cell::RefCell::new(None);
}

/// Takes the server lock for a restore: refused while the server runs.
pub fn lock(data_dir: &Path) -> Result<ServerLock, Refusal> {
    ServerLock::take(data_dir).map_err(|e| match e {
        LockError::Running => Refusal("the server is running: stop it first".into()),
        LockError::Io(e) => Refusal(format!("the server lock cannot be taken: {e}")),
    })
}

/// `YYYYMMDDTHHMMSSZ` of `ms` (UTC).
pub fn stamp_of(ms: i64) -> String {
    let day = Day::from_ms_utc(ms).to_string().replace('-', "");
    let s = ms.div_euclid(1000).rem_euclid(86_400);
    format!("{day}T{:02}{:02}{:02}Z", s / 3600, s / 60 % 60, s % 60)
}

/// Runs a restore (spec "Restore", steps 1 to 6). `_lock` is the server lock, held by the caller.
pub fn run(req: RestoreRequest, _lock: &ServerLock) -> Result<RestoreReport, RestoreError> {
    let refused = |s: String| RestoreError::Refused(Refusal(s));
    let data = req.data_dir.as_path();
    let (db, backups, changes) = (
        data.join(DB_FILE),
        data.join(BACKUP_DIR),
        data.join(CHANGES_DIR),
    );
    // 1. Refuse.
    files::check_owner(data).map_err(RestoreError::Refused)?;
    let copy = files::resolve_copy(&backups, &req.copy).map_err(RestoreError::Refused)?;
    let facts = files::check_copy(&copy).map_err(RestoreError::Refused)?;
    let live_state = files::live_state(&db);
    let live_unreadable = live_state == Live::Unreadable;
    let live_no_place = live_state == Live::NoPlace;
    let live = match &live_state {
        Live::Placed(p) => Some(p.clone()),
        _ => None,
    };
    // The live database's log; when it cannot be read, the newest log (a copy of an older log is then not covered);
    // when it has no place (before v4), none.
    let log_id = match &live_state {
        Live::Placed(p) => Some(p.log_id.clone()),
        Live::NoPlace => None,
        Live::Unreadable => newest_log(&changes).unwrap_or_else(|e| {
            // Fail closed: when the order of logs is not known, no log covers the copy.
            eprintln!("the newest change log is not known ({e}): the copy counts as not covered");
            None
        }),
    }
    .filter(|id| changes.join(id).is_dir());
    let reader = match &log_id {
        Some(id) => Some(
            LogReader::open_current(&changes, id)
                .map_err(|e| refused(format!("the change log is damaged: {e}")))?,
        ),
        None => None,
    };
    let place: Option<Place> = reader
        .as_ref()
        .and_then(|r| place_of_copy(&copy, r).ok().flatten())
        .filter(|p| {
            reader
                .as_ref()
                .is_some_and(|r| matches!(r.covers(p), Coverage::Covered { .. }))
        });
    // A log that ends below the live database's place lost committed entries: it covers nothing.
    let tail_lost = match (&live, &reader) {
        (Some(p), Some(r)) => p.n > r.last_n(),
        _ => false,
    };
    let place = place.filter(|_| !tail_lost);
    let covered = place.is_some();
    if !covered && req.mode == Mode::Default {
        return Err(refused(format!(
            "the change log does not cover {}: what was written after it cannot come back; run again with \
             --no-replay to restore it as it was",
            facts.name
        )));
    }
    let upto = live.as_ref().map_or(i64::MAX, |p| p.n);
    let entries: Vec<LoggedChange> = match (&reader, &place) {
        (Some(r), Some(p)) => r
            .after(p.n)
            .map_err(|e| refused(format!("the change log cannot be read: {e}")))?
            .into_iter()
            .filter(|e| e.n <= upto)
            .collect(),
        _ => Vec::new(),
    };
    // The server's writer tells web and MCP edits from a board's: the copy's, else the live database's, else the log's.
    let writer = files::server_writer_of(&copy)
        .or_else(|| files::server_writer_of(&db))
        .or_else(|| {
            reader
                .as_ref()
                .map(|r| r.server_writer().to_string())
                .filter(|w| !w.is_empty())
        })
        .unwrap_or_default();
    if writer.is_empty() && req.mode == Mode::NoReplay && covered {
        return Err(refused(
            "no server writer can be found (not in the copy, the live database or the change log): \
             --no-replay cannot tell web edits from a board's"
                .into(),
        ));
    }
    let plan = model::plan(&entries, req.mode, covered, &writer);

    // 2. The safety copy.
    let stamp = stamp_of(req.now_ms);
    let before_swap = |error: String| RestoreError::BeforeSwap {
        error,
        failed: Vec::new(),
    };
    let safety = files::safety_copy(&db, &backups, &stamp)
        .map_err(|e| before_swap(format!("the safety copy failed: {e}")))?;
    let live_copied = matches!(safety, SafetyCopy::Copy(_));
    if live_copied && live_unreadable {
        // Read as unreadable a moment ago, copied now: what was planned (every entry, committed or not) is wrong.
        return Err(before_swap(
            "the live database could be copied but not read a moment before: nothing changed; run the restore again"
                .into(),
        ));
    }
    if live_copied {
        // Its safety copy holds every page: the `-wal` is emptied into the file, so the swap never removes pages.
        files::checkpoint_live(&db).map_err(|e| {
            before_swap(format!("the live database could not be checkpointed: {e}"))
        })?;
    }
    let records_left_out = match &safety {
        SafetyCopy::Copy(p) if !covered => files::newest_change_no(&copy)
            .and_then(|n| files::records_changed_after(p, n))
            .ok(),
        _ => None,
    };
    #[cfg(test)]
    AFTER_SAFETY_COPY.with(|h| {
        if let Some(f) = h.borrow().as_ref() {
            f(data)
        }
    });

    // 3. The build, beside the live database.
    let built = files::build_beside(&copy, &db)
        .map_err(|e| before_swap(format!("the restored database could not be made: {e}")))?;
    let job = Build {
        built: &built,
        backups: &backups,
        changes: &changes,
        reader: if covered { reader.as_ref() } else { None },
        live_n: live.as_ref().map(|p| p.n),
        writer: &writer,
        entries: &entries,
        plan: &plan,
        req: &req,
        stamp: &stamp,
        copy_name: &facts.name,
    };
    let mut done = match job.run() {
        Ok(done) => done,
        // 4. Stop before the swap: nothing changed.
        Err(e) => {
            files::discard(&built);
            return Err(e);
        }
    };
    // 5. The swap. Once renamed, the live database names the new log: it stays whatever follows.
    let swapped = match files::swap_in(&built, &db, live_copied) {
        Ok(swapped) => {
            done.new_log.keep();
            swapped
        }
        Err(e) => {
            files::discard(&built);
            return Err(before_swap(format!("the swap failed: {e}")));
        }
    };
    // 6. The summary.
    Ok(RestoreReport {
        copy: facts.name,
        safety,
        db_id: done.db_id,
        replayed: done.replayed,
        not_replayed_server_edits: done.left_out,
        failed: done.failed,
        swapped,
        live_unreadable,
        live_no_place,
        records_left_out,
        log_replayed: if covered { log_id } else { None },
        covered,
        new_log: done.after_copy.is_some(),
        after_copy: done.after_copy,
        accounts: done.accounts,
        devices: done.devices,
        mcp_tokens: done.mcp_tokens,
    })
}

/// Step 3: the build's store, the owners on it, the replay and what follows, up to a closed, `fsync`ed file.
struct Build<'a> {
    built: &'a Path,
    backups: &'a Path,
    changes: &'a Path,
    reader: Option<&'a LogReader>,
    live_n: Option<i64>,
    writer: &'a str,
    entries: &'a [LoggedChange],
    plan: &'a model::ReplayPlan,
    req: &'a RestoreRequest,
    stamp: &'a str,
    copy_name: &'a str,
}

struct Built {
    /// Server-written record edits left out (`--no-replay`).
    left_out: usize,
    /// The log this build started, removed unless the swap happened.
    new_log: StrayLog,
    db_id: String,
    replayed: BTreeMap<Owner, usize>,
    failed: Failed,
    after_copy: Option<PathBuf>,
    accounts: Vec<String>,
    devices: Vec<DeviceRow>,
    mcp_tokens: Vec<TokenRow>,
}

impl Build<'_> {
    fn run(&self) -> Result<Built, RestoreError> {
        let fail = |what: &str, e: StoreError| RestoreError::BeforeSwap {
            error: format!("{what}: {e}"),
            failed: Vec::new(),
        };
        let now = self.req.now_ms;
        let built = {
            let store = Arc::new(
                Store::open_for_restore(self.built, self.reader, self.writer)
                    .map_err(|e| fail("the copy could not be opened", e))?,
            );
            // Entries of the log above the live database's place were never committed: void before anything else.
            if let (Some(r), Some(live_n)) = (self.reader, self.live_n)
                && r.last_n() > live_n
            {
                store
                    .lock()
                    .void_uncommitted(live_n + 1, r.last_n(), now)
                    .map_err(|e| fail("the change log could not be written", e))?;
            }
            let o = Owners::on(&store, now).map_err(|e| fail("the copy could not be opened", e))?;
            let (replayed, failed, left_out) = o.replay(self.entries, self.plan);
            if !failed.is_empty() && !self.req.accept_partial {
                return Err(RestoreError::BeforeSwap {
                    error: format!("{} change(s) could not be replayed", failed.len()),
                    failed,
                });
            }
            let after_name = format!("workout-after-restore-{}.db", self.stamp);
            let new_log = self.req.mode == Mode::NoReplay || self.reader.is_none();
            let mut appended = None;
            let mut stray = StrayLog::none(self.changes);
            let finish = |appended: &mut Option<i64>,
                          stray: &mut StrayLog|
             -> Result<Option<PathBuf>, StoreError> {
                if new_log {
                    store.start_log(self.changes, Some(&after_name), "partial restore", now)?;
                    stray.id = store.log_id();
                } else {
                    store.lock().advance_to_log_end()?;
                }
                o.accounts.end_all_logins()?;
                if self.reader.is_none() {
                    // No log covers the copy: a token removed since it must not come back.
                    o.mcp.revoke_all("restore")?;
                }
                let mode = match self.req.mode {
                    Mode::Default => "default",
                    Mode::NoReplay => "no-replay",
                };
                *appended = Some(store.lock().log_event(
                    now,
                    "restored",
                    json!({
                        "copy": self.copy_name,
                        "mode": mode,
                        "failed": failed.iter().map(|(n, _, _)| *n).collect::<Vec<_>>(),
                    }),
                )?);
                store.lock().quick_check()?;
                if new_log {
                    return Ok(Some(files::copy_store(&store, self.backups, &after_name)?));
                }
                Ok(None)
            };
            let after_copy = match finish(&mut appended, &mut stray) {
                Ok(a) => a,
                Err(e) => {
                    // The entries this build appended to the current log are voided (the next start would too).
                    if let Some(n) = appended.filter(|_| !new_log) {
                        let _ = store.lock().void_uncommitted(n, n, now);
                    }
                    return Err(fail("the restore could not be finished", e));
                }
            };
            let built = Built {
                left_out,
                new_log: stray,
                db_id: store.db_id().map_err(|e| fail("the copy has no id", e))?,
                replayed,
                failed,
                after_copy,
                accounts: o.accounts.list().map_err(|e| fail("accounts", e))?,
                devices: o.devices.list().map_err(|e| fail("devices", e))?,
                mcp_tokens: o.mcp.list().map_err(|e| fail("MCP tokens", e))?,
            };
            drop(o);
            // The last handle closes here: SQLite checkpoints the `-wal` into the file.
            drop(store);
            built
        };
        files::sync_file(self.built).map_err(|e| fail("the restored database", e))?;
        Ok(built)
    }
}

/// A change log a build started: removed when dropped before `keep` (the build failed or the swap did not happen),
/// since no database names it and it has the highest generation.
struct StrayLog {
    changes: PathBuf,
    id: Option<String>,
}

impl StrayLog {
    fn none(changes: &Path) -> StrayLog {
        StrayLog {
            changes: changes.to_path_buf(),
            id: None,
        }
    }

    fn keep(&mut self) {
        self.id = None;
    }
}

impl Drop for StrayLog {
    fn drop(&mut self) {
        if let Some(id) = self.id.take() {
            change_log::remove_log(&self.changes, &id);
        }
    }
}

/// The owners, built on the restored database.
struct Owners {
    records: Records,
    accounts: Accounts,
    devices: Devices,
    mcp: McpAccess,
    pictures: Pictures,
    ha: HaState,
}

impl Owners {
    fn on(store: &Arc<Store>, now_ms: i64) -> Result<Owners, StoreError> {
        let clock = Arc::new(FixedClock::new(now_ms));
        let streams = Arc::new(Streams::new(store.clone(), clock.clone()));
        Ok(Owners {
            records: Records::new(store.clone(), clock.clone())?,
            accounts: Accounts::new(store.clone(), clock.clone(), streams.clone(), None)?,
            devices: Devices::new(store.clone(), clock.clone(), streams),
            mcp: McpAccess::new(store.clone(), clock.clone()),
            pictures: Pictures::new(store.clone(), clock),
            ha: HaState::new(store.clone(), None, None),
        })
    }

    /// Replays the planned entries in order, each through its owner; the counts per owner, the failures, and the
    /// server-written record edits left out.
    fn replay(
        &self,
        entries: &[LoggedChange],
        plan: &model::ReplayPlan,
    ) -> (BTreeMap<Owner, usize>, Failed, usize) {
        let mut replayed = BTreeMap::new();
        let mut failed = Vec::new();
        let mut left_out = 0;
        for e in entries.iter().filter(|e| plan.apply.contains(&e.n)) {
            let only = plan.sets_only.contains(&e.n).then_some(model::KEPT_KINDS);
            let done = match e.owner {
                Owner::Records => self
                    .records
                    .replay(e, only, true)
                    .map(|r| left_out += r.left_out),
                Owner::Accounts => self.accounts.replay(e),
                Owner::Devices => self.devices.replay(e),
                Owner::McpAccess => self.mcp.replay(e),
                Owner::Pictures => self.pictures.replay(e),
                Owner::HomeAssistant => self.ha.replay(e),
                Owner::Log => continue,
            };
            match done {
                Ok(()) => *replayed.entry(e.owner).or_insert(0) += 1,
                Err(err) => failed.push((e.n, e.owner, err.to_string())),
            }
        }
        (replayed, failed, left_out)
    }
}

/// One line of `--list-backups`: a copy (or a `damaged-…` folder), what it holds and whether the log covers it.
#[derive(Debug)]
pub struct BackupRow {
    pub facts: CopyFacts,
    pub coverage: Coverage,
    /// Why the copy cannot be restored (damaged, a newer version, a damaged folder), if so.
    pub problem: Option<String>,
}

/// Every copy in the backup folder and every `damaged-…` folder, newest first. Reads only (the server may run).
pub fn list_backups(data_dir: &Path) -> Result<Vec<BackupRow>, StoreError> {
    let backups = data_dir.join(BACKUP_DIR);
    let changes = data_dir.join(CHANGES_DIR);
    let reader = files::live_place(&data_dir.join(DB_FILE))?
        .and_then(|p| LogReader::open_current(&changes, &p.log_id).ok());
    let mut rows = Vec::new();
    let entries = match std::fs::read_dir(&backups) {
        Ok(e) => e,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(rows),
        Err(e) => return Err(StoreError::Io(e)),
    };
    for entry in entries.flatten() {
        let name = entry.file_name().into_string().unwrap_or_default();
        let path = entry.path();
        let meta = entry.metadata().map_err(StoreError::Io)?;
        let made_ms = meta
            .modified()
            .ok()
            .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok())
            .map_or(0, |d| d.as_millis() as i64);
        let bare = |bytes: u64| CopyFacts {
            name: name.clone(),
            made_ms,
            bytes,
            records: 0,
            sets: 0,
            pictures: 0,
            accounts: 0,
            place: None,
        };
        if name.starts_with("damaged-") && meta.is_dir() {
            let bytes = std::fs::read_dir(&path)
                .map(|d| {
                    d.flatten()
                        .filter_map(|f| f.metadata().ok())
                        .map(|m| m.len())
                        .sum()
                })
                .unwrap_or(0);
            rows.push(BackupRow {
                facts: bare(bytes),
                coverage: Coverage::OtherLog,
                problem: Some("the live database's files as they were before a restore".into()),
            });
            continue;
        }
        if !(name.starts_with("workout-") && name.ends_with(".db")) {
            continue;
        }
        match files::check_copy(&path) {
            Ok(facts) => {
                let coverage = reader
                    .as_ref()
                    .and_then(|r| place_of_copy(&path, r).ok().flatten().map(|p| r.covers(&p)))
                    .unwrap_or(Coverage::OtherLog);
                rows.push(BackupRow {
                    facts,
                    coverage,
                    problem: None,
                });
            }
            Err(r) => rows.push(BackupRow {
                facts: bare(meta.len()),
                coverage: Coverage::OtherLog,
                problem: Some(r.0),
            }),
        }
    }
    rows.sort_by(|a, b| {
        b.facts
            .made_ms
            .cmp(&a.facts.made_ms)
            .then(b.facts.name.cmp(&a.facts.name))
    });
    Ok(rows)
}

/// Removes a kept copy (`before-restore-…`, `after-restore-…`, `pre-v…`, `damaged-…`); the bytes removed.
pub fn remove_copy(data_dir: &Path, name: &str) -> Result<u64, Refusal> {
    files::remove_copy(&data_dir.join(BACKUP_DIR), name)
}
