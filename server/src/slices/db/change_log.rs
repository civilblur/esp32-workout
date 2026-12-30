//! The change log (GLOSSARY "Change log"): every change the slice owners commit, appended before the commit to
//! `<data>/changes/<log id>/<YYYY-MM-DD>.jsonl`, one JSON entry per line, and replayed after a restore (spec
//! `docs/superpowers/specs/2026-12-30-data-safety-design.md`, "The change log"). This module is the only writer of
//! those files; the slices reach it only through `Locked::write`.
//!
//! An entry's number `n` is never used twice. Entries whose commit failed are covered by a later `void` entry; until
//! that `void` is written every logged write fails (fail closed), so no committed entry can follow an uncommitted one
//! without its `void`.

use super::StoreError;
use crate::day::Day;
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::fs::{File, OpenOptions};
use std::io::{Read, Seek, SeekFrom, Write};
use std::path::{Path, PathBuf};

/// Which owner wrote an entry and replays it.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum Owner {
    Records,
    Pictures,
    Accounts,
    Devices,
    McpAccess,
    HomeAssistant,
    Log,
}

/// One change an owner hands to `Locked::write`: what it committed, in its own words (`body`).
#[derive(Debug, Clone, PartialEq)]
pub struct Change {
    pub owner: Owner,
    pub kind: &'static str,
    /// The credential's `id_scope()`, or `seed`, `restore`, `setup`, `pairing`, `device-writer:<writer>`.
    pub by: String,
    pub body: Value,
}

/// One line of the log, as written and as read back.
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct LoggedChange {
    pub n: i64,
    pub at_ms: i64,
    pub by: String,
    pub owner: Owner,
    pub kind: String,
    pub body: Value,
}

// Used from Task 4 on (the owners write through it); the allow goes in Task 6.
#[allow(dead_code)]
/// The open log a store appends to. Lives inside the store's mutex, beside the connection.
#[derive(Debug)]
pub(in crate::slices) struct ChangeLog {
    /// `<changes>/<log id>`.
    dir: PathBuf,
    log_id: String,
    server_writer: String,
    last_n: i64,
    last_at_ms: i64,
    /// The day of the file appended to last.
    last_day: Option<Day>,
    /// Numbers given to entries whose commit did not happen, not yet covered by a written `void`.
    pending_void: Vec<(i64, i64)>,
    #[cfg(test)]
    pub(in crate::slices) fail_next_appends: u32,
    #[cfg(test)]
    pub(in crate::slices) break_next_append_after: Option<usize>,
    #[cfg(test)]
    pub(in crate::slices) fail_void_once: bool,
}

pub const CHANGES_DIR: &str = "changes";

// Used from Task 4 on (the owners write through it); the allow goes in Task 6.
#[allow(dead_code)]
impl ChangeLog {
    /// Starts a new log in `changes_dir`: a new folder and its entry 1, `log/started`.
    pub(in crate::slices) fn start_new(
        changes_dir: &Path,
        server_writer: &str,
        covers_copy: Option<&str>,
        reason: &str,
        now_ms: i64,
    ) -> Result<ChangeLog, StoreError> {
        let io = StoreError::Io;
        private_dir_synced(changes_dir).map_err(io)?;
        let log_id = crate::ids::random_hex(16);
        let dir = changes_dir.join(&log_id);
        private_dir_synced(&dir).map_err(io)?;
        let mut log = ChangeLog::resume(&dir, &log_id, server_writer, 0, 0, None);
        log.append(
            now_ms,
            &[Change {
                owner: Owner::Log,
                kind: "started",
                by: "server".into(),
                body: json!({
                    "server_writer": server_writer,
                    "covers_copy": covers_copy,
                    "reason": reason,
                }),
            }],
        )?;
        Ok(log)
    }

    /// A log that already has entries up to `last_n` (the start check and the reader fill these in).
    pub(in crate::slices) fn resume(
        dir: &Path,
        log_id: &str,
        server_writer: &str,
        last_n: i64,
        last_at_ms: i64,
        last_day: Option<Day>,
    ) -> ChangeLog {
        ChangeLog {
            dir: dir.to_path_buf(),
            log_id: log_id.to_string(),
            server_writer: server_writer.to_string(),
            last_n,
            last_at_ms,
            last_day,
            pending_void: Vec::new(),
            #[cfg(test)]
            fail_next_appends: 0,
            #[cfg(test)]
            break_next_append_after: None,
            #[cfg(test)]
            fail_void_once: false,
        }
    }

    pub(in crate::slices) fn log_id(&self) -> &str {
        &self.log_id
    }

    pub(in crate::slices) fn server_writer(&self) -> &str {
        &self.server_writer
    }

    pub(in crate::slices) fn last_n(&self) -> i64 {
        self.last_n
    }

    pub(in crate::slices) fn dir(&self) -> &Path {
        &self.dir
    }

    pub(in crate::slices) fn has_pending_void(&self) -> bool {
        !self.pending_void.is_empty()
    }

    /// Writes the pending `void` entries, if any. Until this succeeds, every logged write fails.
    pub(in crate::slices) fn write_pending_void(&mut self, now_ms: i64) -> Result<(), StoreError> {
        if self.pending_void.is_empty() {
            return Ok(());
        }
        #[cfg(test)]
        if std::mem::take(&mut self.fail_void_once) {
            return Err(StoreError::Io(std::io::Error::other("test: void refused")));
        }
        let voids: Vec<Change> = self
            .pending_void
            .iter()
            .map(|(from, to)| void_change(*from, *to))
            .collect();
        // A failed void append marks its own number used: it joins the pending list and the next try covers it too.
        let written = self.append_inner(now_ms, &voids)?;
        let _ = written;
        self.pending_void.clear();
        Ok(())
    }

    /// Marks `from..=to` as never committed; the `void` is written before the next append.
    pub(in crate::slices) fn void_later(&mut self, from: i64, to: i64) {
        if from > to {
            return;
        }
        match self.pending_void.last_mut() {
            Some(last) if last.1 + 1 == from => last.1 = to,
            _ => self.pending_void.push((from, to)),
        }
    }

    /// Appends `changes` as the next entries and `fsync`s them; returns their numbers. On any error the numbers stay
    /// used and are marked for a `void`, and the file holds no part of them.
    pub(in crate::slices) fn append(
        &mut self,
        now_ms: i64,
        changes: &[Change],
    ) -> Result<Vec<i64>, StoreError> {
        self.write_pending_void(now_ms)?;
        self.append_inner(now_ms, changes)
    }

    fn append_inner(&mut self, now_ms: i64, changes: &[Change]) -> Result<Vec<i64>, StoreError> {
        if changes.is_empty() {
            return Ok(Vec::new());
        }
        let first = self.last_n + 1;
        let last = self.last_n + changes.len() as i64;
        // The numbers are taken now: whatever happens next, they are never given again.
        self.last_n = last;
        let at_ms = now_ms.max(self.last_at_ms);
        let day = match self.last_day {
            Some(d) if d.0 > Day::from_ms_utc(at_ms).0 => d,
            _ => Day::from_ms_utc(at_ms),
        };
        let mut text = String::new();
        for (i, c) in changes.iter().enumerate() {
            let entry = LoggedChange {
                n: first + i as i64,
                at_ms,
                by: c.by.clone(),
                owner: c.owner,
                kind: c.kind.to_string(),
                body: c.body.clone(),
            };
            let line = serde_json::to_string(&entry)
                .map_err(|e| StoreError::Internal(format!("change log entry: {e}")))?;
            text.push_str(&line);
            text.push('\n');
        }
        match self.write_lines(day, text.as_bytes()) {
            Ok(()) => {
                self.last_at_ms = at_ms;
                self.last_day = Some(day);
                Ok((first..=last).collect())
            }
            Err(e) => {
                self.void_later(first, last);
                eprintln!("change log: {e}; write refused");
                Err(StoreError::Io(e))
            }
        }
    }

    /// Appends whole lines to the day's file. Before: the file is cut back to its last `\n` (a torn tail), and its
    /// length noted; after an error: cut back to that length (best effort), so the file never keeps half a line.
    fn write_lines(&mut self, day: Day, bytes: &[u8]) -> std::io::Result<()> {
        #[cfg(test)]
        if self.fail_next_appends > 0 {
            self.fail_next_appends -= 1;
            return Err(std::io::Error::other("test: append refused"));
        }
        let path = self.dir.join(format!("{day}.jsonl"));
        let new_file = !path.exists();
        let mut options = OpenOptions::new();
        options.create(true).read(true).write(true).truncate(false);
        #[cfg(unix)]
        {
            use std::os::unix::fs::OpenOptionsExt;
            options.mode(0o600);
        }
        let mut file = options.open(&path)?;
        let len = cut_to_last_newline(&mut file)?;
        file.seek(SeekFrom::Start(len))?;
        let written = self.write_all_or_break(&mut file, bytes);
        let synced = written.and_then(|()| file.sync_data());
        if let Err(e) = synced {
            let _ = file.set_len(len);
            let _ = file.sync_data();
            return Err(e);
        }
        if new_file {
            sync_dir(&self.dir)?;
        }
        Ok(())
    }

    #[cfg(not(test))]
    fn write_all_or_break(&mut self, file: &mut File, bytes: &[u8]) -> std::io::Result<()> {
        file.write_all(bytes)
    }

    /// In tests, `break_next_append_after` writes that many bytes and then fails, as a full disk does.
    #[cfg(test)]
    fn write_all_or_break(&mut self, file: &mut File, bytes: &[u8]) -> std::io::Result<()> {
        match self.break_next_append_after.take() {
            Some(n) => {
                file.write_all(&bytes[..n.min(bytes.len())])?;
                Err(std::io::Error::other("test: disk full"))
            }
            None => file.write_all(bytes),
        }
    }
}

fn void_change(from: i64, to: i64) -> Change {
    Change {
        owner: Owner::Log,
        kind: "void",
        by: "server".into(),
        body: json!({"from": from, "to": to}),
    }
}

/// Cuts `file` back to just after its last `\n` (or to 0 when it has none); returns the length kept.
fn cut_to_last_newline(file: &mut File) -> std::io::Result<u64> {
    let len = file.metadata()?.len();
    if len == 0 {
        return Ok(0);
    }
    let mut last = [0u8; 1];
    file.seek(SeekFrom::Start(len - 1))?;
    file.read_exact(&mut last)?;
    if last[0] == b'\n' {
        return Ok(len);
    }
    // Read backwards in blocks for the last newline.
    let mut end = len;
    let mut block = vec![0u8; 4096];
    while end > 0 {
        let start = end.saturating_sub(block.len() as u64);
        let size = (end - start) as usize;
        file.seek(SeekFrom::Start(start))?;
        file.read_exact(&mut block[..size])?;
        if let Some(i) = block[..size].iter().rposition(|b| *b == b'\n') {
            let keep = start + i as u64 + 1;
            file.set_len(keep)?;
            file.sync_data()?;
            return Ok(keep);
        }
        end = start;
    }
    file.set_len(0)?;
    file.sync_data()?;
    Ok(0)
}

/// Makes `dir` (0700) when absent and `fsync`s its parent, so the new folder survives a power cut.
fn private_dir_synced(dir: &Path) -> std::io::Result<()> {
    let existed = dir.is_dir();
    super::backup::private_dir(dir)?;
    if !existed && let Some(parent) = dir.parent() {
        sync_dir(parent)?;
    }
    Ok(())
}

// Used from Task 4 on (the owners write through it); the allow goes in Task 6.
#[allow(dead_code)]
/// `fsync` of a folder: makes a new name in it (a created or renamed file) durable.
pub(in crate::slices) fn sync_dir(dir: &Path) -> std::io::Result<()> {
    #[cfg(unix)]
    {
        File::open(dir)?.sync_all()?;
    }
    #[cfg(not(unix))]
    let _ = dir;
    Ok(())
}

// Used from Task 4 on (the owners write through it); the allow goes in Task 6.
#[allow(dead_code)]
/// Every entry of every day file in `dir`, in file order then line order; a line that does not parse is an error
/// unless it is the unfinished last line of the last file (`skip_partial_tail`).
pub(in crate::slices) fn read_dir_entries(dir: &Path) -> Result<Vec<LoggedChange>, StoreError> {
    let mut files: Vec<PathBuf> = std::fs::read_dir(dir)
        .map_err(StoreError::Io)?
        .filter_map(|e| e.ok().map(|e| e.path()))
        .filter(|p| p.extension().is_some_and(|x| x == "jsonl"))
        .collect();
    files.sort();
    let mut out = Vec::new();
    for path in files {
        let text = std::fs::read(&path).map_err(StoreError::Io)?;
        // Only whole lines: a partial last line (an append under way, or a torn tail) is left alone.
        let whole = match text.iter().rposition(|b| *b == b'\n') {
            Some(i) => &text[..=i],
            None => &text[..0],
        };
        for line in whole.split(|b| *b == b'\n').filter(|l| !l.is_empty()) {
            let entry: LoggedChange = serde_json::from_slice(line).map_err(|e| {
                StoreError::Internal(format!(
                    "change log {} has a line that cannot be read: {e}",
                    path.display()
                ))
            })?;
            out.push(entry);
        }
    }
    Ok(out)
}

#[cfg(test)]
mod tests {
    use super::super::Store;
    use super::*;
    use rusqlite::params;

    const T0: i64 = 1_798_106_400_000;
    const DAY_MS: i64 = 86_400_000;

    fn temp_dir(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!(
            "workoutd-log-{name}-{}-{}",
            std::process::id(),
            crate::ids::random_hex(4)
        ));
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    /// A store on a file with a new log, `query_only` enforced.
    fn store(name: &str) -> (Store, PathBuf) {
        let dir = temp_dir(name);
        let s =
            Store::open_enforcing_with_new_log(&dir.join("workout.db"), &dir.join("changes"), T0)
                .unwrap();
        (s, dir)
    }

    fn change(kind: &'static str, n: i64) -> Change {
        Change {
            owner: Owner::Records,
            kind,
            by: "test:1".into(),
            body: json!({"x": n}),
        }
    }

    /// Writes a `meta` row through `write` and logs one change for it.
    fn logged_write(s: &Store, key: &str, now_ms: i64) -> Result<(), StoreError> {
        s.lock().write(now_ms, |tx| {
            tx.execute(
                "INSERT INTO meta (key, value) VALUES (?1, 'v') \
                 ON CONFLICT(key) DO UPDATE SET value = value || 'v'",
                [key],
            )?;
            Ok::<_, StoreError>(((), vec![change("versions", 0)]))
        })
    }

    fn entries(s: &Store) -> Vec<LoggedChange> {
        let dir = s.lock().log_dir().unwrap();
        read_dir_entries(&dir).unwrap()
    }

    fn state_n(s: &Store) -> i64 {
        s.lock()
            .query_row("SELECT n FROM change_log_state WHERE id = 1", [], |r| {
                r.get(0)
            })
            .unwrap()
    }

    #[test]
    fn entries_get_consecutive_numbers_and_one_line_each() {
        let (s, _dir) = store("numbers");
        logged_write(&s, "a", T0).unwrap();
        s.lock()
            .write(T0, |tx| {
                tx.execute("INSERT INTO meta (key, value) VALUES ('b', '1')", [])?;
                Ok::<_, StoreError>(((), vec![change("versions", 1), change("versions", 2)]))
            })
            .unwrap();
        let e = entries(&s);
        let ns: Vec<i64> = e.iter().map(|e| e.n).collect();
        assert_eq!(ns, [1, 2, 3, 4]);
        assert_eq!(e[0].kind, "started");
        assert_eq!(e[1].owner, Owner::Records);
        assert_eq!(state_n(&s), 4);
    }

    #[test]
    fn a_write_that_changes_rows_without_a_change_is_refused() {
        let (s, _dir) = store("unlogged");
        let out = s.lock().write(T0, |tx| {
            tx.execute("INSERT INTO meta (key, value) VALUES ('sneak', '1')", [])?;
            Ok::<_, StoreError>(((), Vec::new()))
        });
        assert!(matches!(out, Err(StoreError::Internal(m)) if m == "unlogged write"));
        assert_eq!(super::super::meta_get(&s.lock(), "sneak").unwrap(), None);
    }

    #[test]
    fn a_write_outside_write_is_refused_at_runtime() {
        let (s, _dir) = store("readonly");
        let out = s
            .lock()
            .execute("INSERT INTO meta (key, value) VALUES ('sneak', '1')", []);
        let err = out.unwrap_err();
        assert_eq!(
            err.sqlite_error_code(),
            Some(rusqlite::ErrorCode::ReadOnly),
            "{err}"
        );
    }

    #[test]
    fn bookkeeping_cannot_touch_records() {
        let (s, _dir) = store("bookkeeping");
        let mut l = s.lock();
        l.bookkeeping(|b| {
            b.execute(
                "INSERT INTO devices (name, token_hash, created_at_ms) VALUES ('x', 'h', 1)",
                [],
            )
            .map(|_| ())
            .map_err(StoreError::from)
        })
        .unwrap_err();
        // A device row through a logged write, so there is one to touch.
        l.write(T0, |tx| {
            tx.execute(
                "INSERT INTO devices (name, token_hash, created_at_ms) VALUES ('x', 'h', 1)",
                [],
            )?;
            Ok::<_, StoreError>(((), vec![change("paired", 0)]))
        })
        .unwrap();
        let records = l.bookkeeping(|b| {
            b.execute("UPDATE records SET hidden = 1", [])
                .map(|_| ())
                .map_err(StoreError::from)
        });
        assert!(
            matches!(&records, Err(StoreError::Sqlite(e)) if e.sqlite_error_code() == Some(rusqlite::ErrorCode::AuthorizationForStatementDenied)),
            "{records:?}"
        );
        l.bookkeeping(|b| {
            b.execute("UPDATE devices SET last_seen_ms = 1", [])
                .map(|_| ())
                .map_err(StoreError::from)
        })
        .unwrap();
        let name = l.bookkeeping(|b| {
            b.execute("UPDATE devices SET name = 'y'", [])
                .map(|_| ())
                .map_err(StoreError::from)
        });
        assert!(name.is_err());
        l.bookkeeping(|b| {
            b.execute("DELETE FROM web_sessions", [])
                .map(|_| ())
                .map_err(StoreError::from)
        })
        .unwrap();
    }

    #[test]
    fn a_cached_records_update_is_refused_in_bookkeeping() {
        let (s, _dir) = store("cached");
        let mut l = s.lock();
        let sql = "UPDATE meta SET value = 'x' WHERE key = 'nothing'";
        l.write(T0, |tx| {
            tx.prepare_cached(sql)?.execute([])?;
            Ok::<_, StoreError>(((), Vec::new()))
        })
        .unwrap();
        let out = l.bookkeeping(|b| {
            b.prepare_cached(sql)?.execute([])?;
            Ok(())
        });
        assert!(
            out.is_err(),
            "the cached statement is prepared again under the authorizer"
        );
    }

    #[test]
    fn query_only_is_back_on_after_a_failed_write() {
        let (s, _dir) = store("guard");
        let failed = s.lock().write(T0, |tx| {
            tx.execute("INSERT INTO meta (key, value) VALUES ('a', '1')", [])?;
            Err::<((), Vec<Change>), _>(StoreError::Internal("no".into()))
        });
        assert!(failed.is_err());
        let readonly = |s: &Store| {
            s.lock()
                .execute("INSERT INTO meta (key, value) VALUES ('b', '1')", [])
                .unwrap_err()
                .sqlite_error_code()
        };
        assert_eq!(readonly(&s), Some(rusqlite::ErrorCode::ReadOnly));
        let panicked = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
            let _ = s
                .lock()
                .write(T0, |_tx| -> Result<((), Vec<Change>), StoreError> {
                    panic!("a writer panics")
                });
        }));
        assert!(panicked.is_err());
        assert_eq!(readonly(&s), Some(rusqlite::ErrorCode::ReadOnly));
    }

    #[test]
    fn the_state_row_moves_with_each_commit() {
        let (s, _dir) = store("state");
        for i in 0..3 {
            logged_write(&s, "k", T0 + i).unwrap();
            assert_eq!(state_n(&s), entries(&s).last().unwrap().n);
        }
    }

    #[test]
    fn a_failed_append_rolls_back() {
        let (s, _dir) = store("rollback");
        s.lock().log_mut().unwrap().fail_next_appends = 1;
        assert!(matches!(logged_write(&s, "a", T0), Err(StoreError::Io(_))));
        assert_eq!(super::super::meta_get(&s.lock(), "a").unwrap(), None);
        assert_eq!(state_n(&s), 1);
        // The next write first covers number 2 with a void, then takes 4 (3 is the void).
        logged_write(&s, "b", T0).unwrap();
        let e = entries(&s);
        assert_eq!(e[1].kind, "void");
        assert_eq!(e[1].body, json!({"from": 2, "to": 2}));
        assert_eq!(e[2].n, 4);
        assert_eq!(state_n(&s), 4);
    }

    #[test]
    fn a_failed_void_blocks_the_next_logged_write() {
        let (s, _dir) = store("void");
        // A commit that fails after its append: the entry is written, the void pending.
        s.lock().fail_next_commit_for_tests();
        assert!(logged_write(&s, "a", T0).is_err());
        assert_eq!(super::super::meta_get(&s.lock(), "a").unwrap(), None);
        // The void cannot be written now either (it was tried at once and failed).
        assert!(s.lock().log_mut().unwrap().has_pending_void());
        s.lock().log_mut().unwrap().fail_next_appends = 1;
        assert!(logged_write(&s, "b", T0).is_err());
        assert_eq!(super::super::meta_get(&s.lock(), "b").unwrap(), None);
        // Once it can, the voids come first, then the write with a higher number.
        logged_write(&s, "c", T0).unwrap();
        let e = entries(&s);
        let kinds: Vec<&str> = e.iter().map(|e| e.kind.as_str()).collect();
        assert_eq!(kinds, ["started", "versions", "void", "versions"]);
        // 2: the entry whose commit failed; 3 and up: the void attempts that failed (merged into one range).
        assert_eq!(e[2].body["from"], json!(2));
        assert!(e[3].n > e[2].n);
        assert_eq!(e[2].body["to"], json!(e[2].n - 1));
    }

    #[test]
    fn a_failed_state_update_voids_the_entries() {
        let (s, _dir) = store("stateupdate");
        let (log_id, n): (String, i64) = s
            .lock()
            .query_row("SELECT log_id, n FROM change_log_state", [], |r| {
                Ok((r.get(0)?, r.get(1)?))
            })
            .unwrap();
        // No state row: the UPDATE after the append moves 0 rows. The void tried at once fails too.
        super::super::seams::with_connection(&s, |c| c.execute("DELETE FROM change_log_state", []))
            .unwrap();
        s.lock().fail_next_commit_for_tests_void_only();
        assert!(logged_write(&s, "a", T0).is_err());
        assert_eq!(super::super::meta_get(&s.lock(), "a").unwrap(), None);
        assert!(s.lock().log_mut().unwrap().has_pending_void());
        super::super::seams::with_connection(&s, |c| {
            c.execute(
                "INSERT INTO change_log_state (id, log_id, n) VALUES (1, ?1, ?2)",
                rusqlite::params![log_id, n],
            )
        })
        .unwrap();
        // Refused while the void cannot be written.
        s.lock().log_mut().unwrap().fail_next_appends = 1;
        assert!(logged_write(&s, "b", T0).is_err());
        assert_eq!(super::super::meta_get(&s.lock(), "b").unwrap(), None);
        logged_write(&s, "c", T0).unwrap();
        let e = entries(&s);
        let kinds: Vec<&str> = e.iter().map(|e| e.kind.as_str()).collect();
        assert_eq!(kinds, ["started", "versions", "void", "versions"]);
        assert_eq!(e[2].body["from"], json!(2));
    }

    #[test]
    fn a_panic_after_the_append_voids_the_entries() {
        let (s, _dir) = store("panic");
        // The closure's panic comes before the append; a panic between append and commit is the guard's case, so
        // test the guard itself.
        let mut l = s.lock();
        let log = l.log_mut().unwrap();
        let numbers = log.append(T0, &[change("versions", 0)]).unwrap();
        drop(super::super::VoidOnDrop {
            log,
            range: Some((numbers[0], numbers[0])),
            now_ms: T0,
        });
        drop(l);
        let e = entries(&s);
        assert_eq!(e.last().unwrap().kind, "void");
        assert_eq!(e.last().unwrap().body, json!({"from": 2, "to": 2}));
    }

    #[test]
    fn a_number_is_never_used_twice() {
        let (s, _dir) = store("twice");
        logged_write(&s, "a", T0).unwrap();
        s.lock().log_mut().unwrap().fail_next_appends = 2;
        assert!(logged_write(&s, "b", T0).is_err());
        assert!(logged_write(&s, "c", T0).is_err());
        logged_write(&s, "d", T0).unwrap();
        logged_write(&s, "e", T0).unwrap();
        let ns: Vec<i64> = entries(&s).iter().map(|e| e.n).collect();
        let mut sorted = ns.clone();
        sorted.dedup();
        assert_eq!(ns, sorted, "no number twice: {ns:?}");
    }

    #[test]
    fn a_disk_full_append_leaves_no_partial_line() {
        let (s, _dir) = store("diskfull");
        logged_write(&s, "a", T0).unwrap();
        s.lock().log_mut().unwrap().break_next_append_after = Some(10);
        assert!(logged_write(&s, "b", T0).is_err());
        logged_write(&s, "c", T0).unwrap();
        let e = entries(&s);
        let kinds: Vec<&str> = e.iter().map(|e| e.kind.as_str()).collect();
        assert_eq!(kinds, ["started", "versions", "void", "versions"]);
        assert_eq!(e[2].body, json!({"from": 3, "to": 3}));
        // Every line of the file parses (no half line from the failed append).
        let dir = s.lock().log_dir().unwrap();
        for f in std::fs::read_dir(&dir).unwrap() {
            let text = std::fs::read_to_string(f.unwrap().path()).unwrap();
            assert!(text.ends_with('\n'));
            for line in text.lines() {
                serde_json::from_str::<LoggedChange>(line).unwrap();
            }
        }
    }

    #[test]
    fn a_clock_step_back_stays_in_the_newest_file() {
        let (s, _dir) = store("clock");
        logged_write(&s, "a", T0 + DAY_MS).unwrap();
        logged_write(&s, "b", T0).unwrap();
        let e = entries(&s);
        assert_eq!(e[2].at_ms, T0 + DAY_MS);
        let dir = s.lock().log_dir().unwrap();
        let mut names: Vec<String> = std::fs::read_dir(&dir)
            .unwrap()
            .map(|f| f.unwrap().file_name().into_string().unwrap())
            .collect();
        names.sort();
        assert_eq!(
            names,
            [
                format!("{}.jsonl", Day::from_ms_utc(T0)),
                format!("{}.jsonl", Day::from_ms_utc(T0 + DAY_MS))
            ]
        );
        let newest = std::fs::read_to_string(dir.join(&names[1])).unwrap();
        assert_eq!(newest.lines().count(), 2);
    }

    #[test]
    fn a_new_day_starts_a_new_file_and_fsyncs_the_folder() {
        let (s, _dir) = store("newday");
        logged_write(&s, "a", T0 + DAY_MS).unwrap();
        let dir = s.lock().log_dir().unwrap();
        assert!(
            dir.join(format!("{}.jsonl", Day::from_ms_utc(T0 + DAY_MS)))
                .exists()
        );
        assert!(dir.join(format!("{}.jsonl", Day::from_ms_utc(T0))).exists());
    }

    #[cfg(unix)]
    #[test]
    fn files_are_0600_and_folders_0700() {
        use std::os::unix::fs::PermissionsExt;
        let (s, dir) = store("modes");
        logged_write(&s, "a", T0).unwrap();
        let mode = |p: &Path| std::fs::metadata(p).unwrap().permissions().mode() & 0o777;
        let log = s.lock().log_dir().unwrap();
        assert_eq!(mode(&dir.join("changes")), 0o700);
        assert_eq!(mode(&log), 0o700);
        for f in std::fs::read_dir(&log).unwrap() {
            assert_eq!(mode(&f.unwrap().path()), 0o600);
        }
    }

    #[test]
    fn replay_sets_n_and_appends_nothing() {
        let (s, _dir) = store("replay");
        let before = entries(&s).len();
        s.lock()
            .replay(7, |tx| {
                tx.execute(
                    "INSERT INTO meta (key, value) VALUES ('r', ?1)",
                    params!["1"],
                )?;
                Ok::<_, StoreError>(())
            })
            .unwrap();
        assert_eq!(state_n(&s), 7);
        assert_eq!(entries(&s).len(), before);
        assert_eq!(
            super::super::meta_get(&s.lock(), "r").unwrap(),
            Some("1".into())
        );
    }
}
