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
use rusqlite::OptionalExtension;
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

/// The parts of a line that the start check, the list, pruning and the order of logs need (spec "Reading"): the
/// body is skipped but for a `void`'s range and a `started` entry's writer and copy, so a picture's bytes are never
/// held in memory. A restore reads the whole entries it replays (`LogReader::after`).
#[derive(Debug, Clone, Deserialize)]
pub(in crate::slices) struct SlimEntry {
    pub n: i64,
    pub at_ms: i64,
    pub owner: Owner,
    pub kind: String,
    #[serde(default)]
    pub body: SlimBody,
}

#[derive(Debug, Clone, Default)]
pub(in crate::slices) struct SlimBody {
    from: Option<i64>,
    to: Option<i64>,
    server_writer: Option<String>,
    covers_copy: Option<String>,
}

impl<'de> Deserialize<'de> for SlimBody {
    fn deserialize<D: serde::Deserializer<'de>>(d: D) -> Result<SlimBody, D::Error> {
        use serde::de::{IgnoredAny, MapAccess, SeqAccess, Visitor};
        struct V;
        impl<'de> Visitor<'de> for V {
            type Value = SlimBody;
            fn expecting(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
                f.write_str("a change log entry's body")
            }
            fn visit_map<A: MapAccess<'de>>(self, mut m: A) -> Result<SlimBody, A::Error> {
                let mut b = SlimBody::default();
                while let Some(key) = m.next_key::<String>()? {
                    match key.as_str() {
                        "from" => b.from = m.next_value::<Value>()?.as_i64(),
                        "to" => b.to = m.next_value::<Value>()?.as_i64(),
                        "server_writer" => {
                            b.server_writer = m.next_value::<Value>()?.as_str().map(str::to_string)
                        }
                        "covers_copy" => {
                            b.covers_copy = m.next_value::<Value>()?.as_str().map(str::to_string)
                        }
                        _ => {
                            m.next_value::<IgnoredAny>()?;
                        }
                    }
                }
                Ok(b)
            }
            fn visit_seq<A: SeqAccess<'de>>(self, mut s: A) -> Result<SlimBody, A::Error> {
                while s.next_element::<IgnoredAny>()?.is_some() {}
                Ok(SlimBody::default())
            }
            fn visit_bool<E>(self, _: bool) -> Result<SlimBody, E> {
                Ok(SlimBody::default())
            }
            fn visit_i64<E>(self, _: i64) -> Result<SlimBody, E> {
                Ok(SlimBody::default())
            }
            fn visit_u64<E>(self, _: u64) -> Result<SlimBody, E> {
                Ok(SlimBody::default())
            }
            fn visit_f64<E>(self, _: f64) -> Result<SlimBody, E> {
                Ok(SlimBody::default())
            }
            fn visit_str<E>(self, _: &str) -> Result<SlimBody, E> {
                Ok(SlimBody::default())
            }
            fn visit_unit<E>(self) -> Result<SlimBody, E> {
                Ok(SlimBody::default())
            }
            fn visit_none<E>(self) -> Result<SlimBody, E> {
                Ok(SlimBody::default())
            }
        }
        d.deserialize_any(V)
    }
}

/// The open log a store appends to. Lives inside the store's mutex, beside the connection.
#[derive(Debug)]
pub(in crate::slices) struct ChangeLog {
    /// `<changes>/<log id>`.
    dir: PathBuf,
    log_id: String,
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

impl ChangeLog {
    /// Starts a new log in `changes_dir`, atomically: built in `.new-<id>/` (its `GENERATION`, then entry 1
    /// `log/started`, each `fsync`ed), then renamed to `<id>/` and `changes/` `fsync`ed. An interrupted start leaves
    /// only a `.new-*` folder, which nothing reads and the next start removes. A folder whose generation cannot be
    /// read is quarantined, not a reason to refuse: the new log is numbered past the readable ones, and names it (in
    /// `GENERATION`, in its `started` entry and in a server line); `newest_log` refuses while it is there.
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
        let staging = changes_dir.join(format!("{STARTING_PREFIX}{log_id}"));
        // The log's place in the order of logs: never the clock (it can step back), and never pruned.
        let Numbering {
            highest,
            unreadable,
            incomplete_listing,
        } = highest_generation(changes_dir).map_err(io)?;
        let generation = highest
            .checked_add(1)
            .ok_or_else(|| StoreError::Internal("no change log generation is left".into()))?;
        if incomplete_listing {
            eprintln!(
                "change log: changes/ could not be listed whole: the new log is quarantined from the order of logs \
                 (marked {INCOMPLETE_LISTING}); a restore of an unreadable live database refuses while another log \
                 folder is there"
            );
        }
        for name in &unreadable {
            eprintln!(
                "change log folder {name} has no readable generation: quarantined (left out of the order of logs); \
                 a restore of an unreadable live database refuses until it is moved out of changes/"
            );
        }
        let started = (|| -> Result<ChangeLog, StoreError> {
            private_dir_synced(&staging).map_err(io)?;
            write_generation(&staging, generation, &unreadable, incomplete_listing).map_err(io)?;
            let mut log = ChangeLog::resume(&staging, &log_id, 0, 0, None);
            let mut body = json!({
                "server_writer": server_writer,
                "covers_copy": covers_copy,
                "reason": reason,
            });
            if !unreadable.is_empty() {
                body["unreadable"] = json!(unreadable);
            }
            if incomplete_listing {
                body["incomplete_listing"] = json!(true);
            }
            log.append(
                now_ms,
                &[Change {
                    owner: Owner::Log,
                    kind: "started",
                    by: "server".into(),
                    body,
                }],
            )?;
            std::fs::rename(&staging, &dir).map_err(io)?;
            sync_dir(changes_dir).map_err(io)?;
            log.dir = dir.clone();
            Ok(log)
        })();
        if started.is_err() {
            // Both are this start's own folders: no database names them.
            let _ = std::fs::remove_dir_all(&staging);
            let _ = std::fs::remove_dir_all(&dir);
        }
        started
    }

    /// A log that already has entries up to `last_n` (the start check and the reader fill these in).
    pub(in crate::slices) fn resume(
        dir: &Path,
        log_id: &str,
        last_n: i64,
        last_at_ms: i64,
        last_day: Option<Day>,
    ) -> ChangeLog {
        ChangeLog {
            dir: dir.to_path_buf(),
            log_id: log_id.to_string(),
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

    pub(in crate::slices) fn last_n(&self) -> i64 {
        self.last_n
    }

    #[cfg(test)]
    pub(in crate::slices) fn dir(&self) -> &Path {
        &self.dir
    }

    #[cfg(test)]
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
            // A line the reader could not parse back (nested too deep for serde_json, say) would leave the log
            // damaged and every restore refused: such a write is refused before a number is taken or a byte written.
            serde_json::from_str::<LoggedChange>(&line).map_err(|e| {
                StoreError::Internal(format!("change log entry would not read back: {e}"))
            })?;
            text.push_str(&line);
            text.push('\n');
        }
        // The numbers are taken now: whatever happens next, they are never given again.
        self.last_n = last;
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

/// The place a copy holds in `change_log_state`, if it has one (a copy from before v4 has none).
pub(in crate::slices) fn stored_place(copy: &Path) -> Result<Option<Place>, StoreError> {
    let c = super::backup::open_immutable(copy)?;
    let has_state: i64 = c.query_row(
        "SELECT count(*) FROM sqlite_schema WHERE type = 'table' AND name = 'change_log_state'",
        [],
        |r| r.get(0),
    )?;
    if has_state == 0 {
        return Ok(None);
    }
    Ok(c.query_row(
        "SELECT log_id, n FROM change_log_state WHERE id = 1",
        [],
        |r| {
            Ok(Place {
                log_id: r.get(0)?,
                n: r.get(1)?,
            })
        },
    )
    .optional()?)
}

/// The file in a log's folder that holds its generation: 1 for the first log in `changes/`, then one more than the
/// highest there each time a log starts. Written once, `fsync`ed with the folder; pruning never removes it.
pub(in crate::slices) const GENERATION_FILE: &str = "GENERATION";

/// The prefix of a log folder being started (`.new-<id>`): never read as a log; removed at the next start.
pub(in crate::slices) const STARTING_PREFIX: &str = ".new-";

/// A log's generation, read from its folder (the first line of `GENERATION`).
pub(in crate::slices) fn generation_of(dir: &Path) -> std::io::Result<u64> {
    generation_file(dir).map(|g| g.generation)
}

/// `GENERATION`: the generation, then one `unreadable <folder>` line per folder left out when this log was numbered.
fn generation_file(dir: &Path) -> std::io::Result<GenerationFile> {
    let text = std::fs::read_to_string(dir.join(GENERATION_FILE))?;
    let mut lines = text.lines();
    let generation = lines
        .next()
        .and_then(|l| l.trim().parse().ok())
        .ok_or_else(|| std::io::Error::other(format!("{} has no generation", dir.display())))?;
    let rest: Vec<&str> = lines.collect();
    Ok(GenerationFile {
        generation,
        unreadable: rest
            .iter()
            .filter_map(|l| l.strip_prefix("unreadable "))
            .map(str::to_string)
            .collect(),
        incomplete_listing: rest.contains(&INCOMPLETE_LISTING),
    })
}

/// A log folder's `GENERATION` file.
#[derive(Debug, PartialEq, Eq)]
struct GenerationFile {
    generation: u64,
    /// Folders left out (unreadable) when this log was numbered.
    unreadable: Vec<String>,
    /// `changes/` could not be listed whole when this log was numbered.
    incomplete_listing: bool,
}

fn write_generation(
    dir: &Path,
    generation: u64,
    unreadable: &[String],
    incomplete_listing: bool,
) -> std::io::Result<()> {
    let path = dir.join(GENERATION_FILE);
    let mut f = OpenOptions::new()
        .write(true)
        .create_new(true)
        .open(&path)?;
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        f.set_permissions(std::fs::Permissions::from_mode(0o600))?;
    }
    let mut text = format!("{generation}\n");
    for name in unreadable {
        text.push_str(&format!("unreadable {name}\n"));
    }
    if incomplete_listing {
        text.push_str(INCOMPLETE_LISTING);
        text.push('\n');
    }
    f.write_all(text.as_bytes())?;
    f.sync_all()?;
    sync_dir(dir)
}

/// The highest readable generation among the log folders in `changes_dir` (0 when there is none), and the folders
/// whose generation cannot be read (quarantined: left out, never a reason to refuse a start). `.new-*` folders are
/// interrupted starts: not logs. Only a `changes/` that cannot be listed is an error.
fn highest_generation(changes_dir: &Path) -> std::io::Result<Numbering> {
    let entries = match std::fs::read_dir(changes_dir) {
        Ok(e) => e,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(Numbering::default()),
        Err(e) => return Err(e),
    };
    let mut highest = 0;
    let mut unreadable = Vec::new();
    let mut incomplete_listing = false;
    for entry in entries {
        #[cfg(test)]
        let entry = if FAIL_LISTING_ENTRY.with(|f| f.replace(false)) {
            Err(std::io::Error::other("test: entry refused"))
        } else {
            entry
        };
        let entry = match entry {
            Ok(entry) => entry,
            Err(e) => {
                // No name to quarantine: the whole listing is marked, never a placeholder name.
                eprintln!("change log: an entry of changes/ cannot be read ({e})");
                incomplete_listing = true;
                continue;
            }
        };
        let name = entry.file_name().to_string_lossy().into_owned();
        if name.starts_with(STARTING_PREFIX) {
            continue;
        }
        match entry.file_type() {
            Ok(t) if t.is_dir() => {}
            Ok(_) => continue,
            Err(_) => {
                unreadable.push(name);
                continue;
            }
        }
        match generation_of(&entry.path()) {
            Ok(g) => highest = highest.max(g),
            Err(_) => unreadable.push(name),
        }
    }
    unreadable.sort();
    Ok(Numbering {
        highest,
        unreadable,
        incomplete_listing,
    })
}

/// What `highest_generation` saw in `changes/`.
#[derive(Debug, Default)]
struct Numbering {
    highest: u64,
    /// Folders whose generation cannot be read, by name.
    unreadable: Vec<String>,
    /// An entry of `changes/` could not be read at all (no name): the new log's place in the order is unknown.
    incomplete_listing: bool,
}

/// The `GENERATION` line of a log numbered from an incomplete listing of `changes/`.
const INCOMPLETE_LISTING: &str = "incomplete-listing";

#[cfg(test)]
thread_local! {
    /// The next entry `highest_generation` lists fails (a test of an incomplete listing).
    pub(in crate::slices) static FAIL_LISTING_ENTRY: std::cell::Cell<bool> =
        const { std::cell::Cell::new(false) };
}

/// Removes the folder of a log a failed restore started (best effort: no database names it).
pub(in crate::slices) fn remove_log(changes_dir: &Path, log_id: &str) {
    if log_id.is_empty() || log_id.contains('/') || log_id.starts_with('.') {
        return;
    }
    if let Err(e) = std::fs::remove_dir_all(changes_dir.join(log_id)) {
        eprintln!("change log {log_id} (started by a restore that did not finish) stays: {e}");
    }
}

/// Removes the `.new-*` folders of interrupted log starts (best effort: one that stays is never read). Only the start
/// check calls it, under the server lock.
pub(in crate::slices) fn remove_interrupted_starts(changes_dir: &Path) {
    let Ok(entries) = std::fs::read_dir(changes_dir) else {
        return;
    };
    for entry in entries.flatten() {
        let name = entry.file_name().to_string_lossy().into_owned();
        if name.starts_with(STARTING_PREFIX) {
            match std::fs::remove_dir_all(entry.path()) {
                Ok(()) => eprintln!("change log: removed {name} (a log start that did not finish)"),
                Err(e) => {
                    eprintln!("change log: {name} (a log start that did not finish) stays: {e}")
                }
            }
        }
    }
}

/// The newest log in `changes_dir` (a restore whose live database cannot be read): the highest generation. Fails
/// closed: a folder that cannot be listed, one without a readable generation, two with the same one, or a log with no
/// readable entries is an error, so the copy then counts as not covered.
pub(in crate::slices) fn newest_log(changes_dir: &Path) -> Result<Option<String>, StoreError> {
    let folders = match std::fs::read_dir(changes_dir) {
        Ok(f) => f,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(None),
        Err(e) => return Err(StoreError::Io(e)),
    };
    let mut logs: Vec<(u64, String)> = Vec::new();
    let mut numbered_without: Vec<(String, String)> = Vec::new();
    let mut incomplete: Vec<String> = Vec::new();
    for entry in folders {
        let entry = entry.map_err(StoreError::Io)?;
        if !entry.file_type().map_err(StoreError::Io)?.is_dir() {
            continue;
        }
        let name = entry
            .file_name()
            .into_string()
            .map_err(|_| StoreError::Internal("a change log folder name is not UTF-8".into()))?;
        if name.starts_with(STARTING_PREFIX) {
            continue;
        }
        let GenerationFile {
            generation,
            unreadable,
            incomplete_listing,
        } = generation_file(&entry.path()).map_err(|e| {
            StoreError::Internal(format!(
                "change log folder {name} has no readable generation ({e}): move it out of changes/"
            ))
        })?;
        numbered_without.extend(unreadable.into_iter().map(|u| (name.clone(), u)));
        if incomplete_listing {
            incomplete.push(name.clone());
        }
        if read_slim_entries(&entry.path())?.is_empty() {
            return Err(StoreError::Internal(format!(
                "change log {name} holds no entry"
            )));
        }
        logs.push((generation, name));
    }
    logs.sort();
    // A log numbered from an incomplete listing: its place among the others is unknown.
    if let Some(log) = incomplete.first()
        && logs.len() > 1
    {
        return Err(StoreError::Internal(format!(
            "change log {log} was numbered while changes/ could not be listed whole: the order of logs is unknown"
        )));
    }
    if logs.windows(2).any(|w| w[0].0 == w[1].0) {
        return Err(StoreError::Internal(
            "two change logs have the same generation".into(),
        ));
    }
    // A log numbered while a folder could not be read: that folder's place in the order is unknown.
    if let Some((log, folder)) = numbered_without
        .iter()
        .find(|(_, folder)| logs.iter().any(|(_, name)| name == folder))
    {
        return Err(StoreError::Internal(format!(
            "change log {log} was numbered while {folder} could not be read: their order is unknown; move {folder} \
             out of changes/"
        )));
    }
    Ok(logs.pop().map(|(_, name)| name))
}

/// Prunes the change log with the backups (spec "Keeping and pruning"), after `backup::prune`: a day file of the
/// current log goes when every entry in it is at or below the smallest place among the kept daily backups of that log;
/// folders of other logs go when no kept daily backup names them; today's file always stays; with no kept daily backup
/// placed in the current log, 8 days of its files stay. A daily backup that cannot be read stops the pruning (nothing
/// removed). Returns the files and folders removed.
pub fn prune(
    changes_dir: &Path,
    backup_dir: &Path,
    current_log: &str,
    today: &str,
) -> std::io::Result<usize> {
    let mut places = Vec::new();
    for entry in std::fs::read_dir(backup_dir)? {
        let name = entry?.file_name().into_string().unwrap_or_default();
        let is_daily = name
            .strip_prefix("workout-")
            .and_then(|n| n.strip_suffix(".db"))
            .is_some_and(|day| Day::parse(day).is_some());
        if !is_daily {
            continue;
        }
        match stored_place(&backup_dir.join(&name)) {
            Ok(Some(p)) => places.push(p),
            Ok(None) => {}
            Err(e) => {
                eprintln!("change log prune skipped: {name} cannot be read: {e}");
                return Ok(0);
            }
        }
    }
    let mut removed = 0;
    // Other logs no kept daily backup names. A quarantined folder (no readable generation, or named unreadable by a
    // log) is never removed here: it stays until it is moved out by hand.
    let mut folders = Vec::new();
    for entry in std::fs::read_dir(changes_dir)? {
        let entry = entry?;
        let name = entry.file_name().into_string().unwrap_or_default();
        if name != current_log && entry.file_type()?.is_dir() {
            folders.push((name, entry.path()));
        }
    }
    let mut quarantined: Vec<String> = Vec::new();
    for dir in
        std::iter::once(changes_dir.join(current_log)).chain(folders.iter().map(|(_, p)| p.clone()))
    {
        if let Ok(g) = generation_file(&dir) {
            quarantined.extend(g.unreadable);
        }
    }
    for (name, path) in &folders {
        if places.iter().any(|p| p.log_id == *name) {
            continue;
        }
        let interrupted = name.starts_with(STARTING_PREFIX);
        if !interrupted && (quarantined.contains(name) || generation_file(path).is_err()) {
            eprintln!(
                "change log prune: {name} is quarantined: kept until it is moved out of changes/"
            );
            continue;
        }
        std::fs::remove_dir_all(path)?;
        eprintln!("change log prune: removed folder {name} (no kept daily backup names it)");
        removed += 1;
    }
    // The current log's day files.
    let dir = changes_dir.join(current_log);
    let mut files: Vec<(Day, PathBuf)> = std::fs::read_dir(&dir)?
        .map(|e| e.map(|e| e.path()))
        .collect::<std::io::Result<Vec<_>>>()?
        .into_iter()
        .filter_map(|p| {
            let day = Day::parse(p.file_stem()?.to_str()?)?;
            (p.extension()? == "jsonl").then_some((day, p))
        })
        .collect();
    files.sort();
    let today = Day::parse(today);
    let newest = files.last().map(|(d, _)| *d);
    let floor = places
        .iter()
        .filter(|p| p.log_id == current_log)
        .map(|p| p.n)
        .min();
    let mut removed_here = 0;
    for (day, path) in &files {
        // Today's file and the newest stay (the newest is where the next entry goes).
        if Some(*day) == today || Some(*day) == newest {
            continue;
        }
        let goes = match floor {
            Some(floor) => max_n_in(path)?.is_some_and(|max| max <= floor),
            None => today.is_some_and(|t| day.0 < t.plus(-7).0),
        };
        if goes {
            std::fs::remove_file(path)?;
            removed_here += 1;
        }
    }
    if removed_here > 0 {
        sync_dir(&dir)?;
    }
    if removed > 0 {
        sync_dir(changes_dir)?;
    }
    Ok(removed + removed_here)
}

/// The highest number in a day file's whole lines (`None` when it holds none, or a line does not parse: kept).
fn max_n_in(path: &Path) -> std::io::Result<Option<i64>> {
    let text = std::fs::read(path)?;
    let mut max = None;
    for line in text.split(|b| *b == b'\n').filter(|l| !l.is_empty()) {
        match serde_json::from_slice::<SlimEntry>(line) {
            Ok(e) => max = max.max(Some(e.n)),
            Err(_) => return Ok(None),
        }
    }
    Ok(max)
}

/// Every entry of every day file in `dir`, in file order then line order; a line that does not parse is an error.
/// Only whole lines: an unfinished last line (an append under way, or a torn tail) is left alone.
#[cfg(test)]
pub(in crate::slices) fn read_dir_entries(dir: &Path) -> Result<Vec<LoggedChange>, StoreError> {
    read_entries_where(dir, |_| true)
}

/// `read_dir_entries` with only the slim parts of each line.
pub(in crate::slices) fn read_slim_entries(dir: &Path) -> Result<Vec<SlimEntry>, StoreError> {
    let mut out = Vec::new();
    for_each_line(dir, |path, line| {
        out.push(parse_line::<SlimEntry>(path, line)?);
        Ok(())
    })?;
    Ok(out)
}

/// The whole entries whose slim parts `keep` accepts (each line is read slim first, whole only when kept).
fn read_entries_where(
    dir: &Path,
    mut keep: impl FnMut(&SlimEntry) -> bool,
) -> Result<Vec<LoggedChange>, StoreError> {
    let mut out = Vec::new();
    for_each_line(dir, |path, line| {
        if keep(&parse_line::<SlimEntry>(path, line)?) {
            out.push(parse_line::<LoggedChange>(path, line)?);
        }
        Ok(())
    })?;
    Ok(out)
}

fn parse_line<T: serde::de::DeserializeOwned>(path: &Path, line: &[u8]) -> Result<T, StoreError> {
    serde_json::from_slice(line).map_err(|e| {
        StoreError::Internal(format!(
            "change log {} has a line that cannot be read: {e}",
            path.display()
        ))
    })
}

/// Calls `f` with each whole line of each day file of `dir`, files in name (day) order. Read errors are errors.
fn for_each_line(
    dir: &Path,
    mut f: impl FnMut(&Path, &[u8]) -> Result<(), StoreError>,
) -> Result<(), StoreError> {
    let mut files: Vec<PathBuf> = std::fs::read_dir(dir)
        .map_err(StoreError::Io)?
        .map(|e| e.map(|e| e.path()))
        .collect::<std::io::Result<Vec<_>>>()
        .map_err(StoreError::Io)?
        .into_iter()
        .filter(|p| p.extension().is_some_and(|x| x == "jsonl"))
        .collect();
    files.sort();
    for path in files {
        let text = std::fs::read(&path).map_err(StoreError::Io)?;
        let whole = match text.iter().rposition(|b| *b == b'\n') {
            Some(i) => &text[..=i],
            None => &text[..0],
        };
        for line in whole.split(|b| *b == b'\n').filter(|l| !l.is_empty()) {
            f(&path, line)?;
        }
    }
    Ok(())
}

/// A copy's place in a change log: the log and the number of the last entry it holds.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Place {
    pub log_id: String,
    pub n: i64,
}

/// Whether the current log can bring back what was written after a copy.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Coverage {
    /// Every entry after the copy's place is in the log; `entries` of them are owners' changes.
    Covered { entries: usize },
    /// The copy has no place, or one in another log.
    OtherLog,
}

/// A log read whole, read-only (also while the server appends to it): entries sorted by `n`, checked for duplicates
/// and for gaps no `void` explains (spec "Reading").
#[derive(Debug)]
pub struct LogReader {
    dir: PathBuf,
    log_id: String,
    /// The first number the log still holds (1 unless pruned).
    first_n: i64,
    server_writer: String,
    covers_copy: Option<String>,
    entries: Vec<SlimEntry>,
    voided: Vec<(i64, i64)>,
    last_n: i64,
    last_at_ms: i64,
    last_day: Option<Day>,
}

impl LogReader {
    /// The log `log_id` in `changes_dir` (the one the live database names).
    pub fn open_current(changes_dir: &Path, log_id: &str) -> Result<LogReader, StoreError> {
        LogReader::open_dir(&changes_dir.join(log_id), log_id)
    }

    pub(in crate::slices) fn open_dir(dir: &Path, log_id: &str) -> Result<LogReader, StoreError> {
        let mut entries = read_slim_entries(dir)?;
        entries.sort_by_key(|e| e.n);
        let damaged =
            |n: i64| StoreError::Internal(format!("change log {log_id} is damaged at {n}"));
        for pair in entries.windows(2) {
            if pair[0].n == pair[1].n {
                return Err(damaged(pair[1].n));
            }
        }
        let voided: Vec<(i64, i64)> = entries
            .iter()
            .filter(|e| e.owner == Owner::Log && e.kind == "void")
            .filter_map(|e| Some((e.body.from?, e.body.to?)))
            .collect();
        let is_voided = |n: i64| voided.iter().any(|(a, b)| *a <= n && n <= *b);
        let last_n = entries.last().map_or(0, |e| e.n);
        // A pruned log starts later (spec "Keeping and pruning"): its numbers are whole from its first entry on.
        let first_n = entries.first().map_or(1, |e| e.n);
        let present: std::collections::HashSet<i64> = entries.iter().map(|e| e.n).collect();
        if let Some(missing) = (first_n..=last_n).find(|n| !present.contains(n) && !is_voided(*n)) {
            return Err(damaged(missing));
        }
        let started = entries
            .iter()
            .find(|e| e.owner == Owner::Log && e.kind == "started");
        // Only a pruned log may have lost its `started` entry.
        if started.is_none() && first_n <= 1 {
            return Err(damaged(1));
        }
        let server_writer = started
            .and_then(|e| e.body.server_writer.clone())
            .unwrap_or_default();
        let covers_copy = started.and_then(|e| e.body.covers_copy.clone());
        let last_at_ms = entries.iter().map(|e| e.at_ms).max().unwrap_or(0);
        let last_day = newest_day_file(dir);
        Ok(LogReader {
            dir: dir.to_path_buf(),
            log_id: log_id.to_string(),
            first_n,
            server_writer,
            covers_copy,
            entries,
            voided,
            last_n,
            last_at_ms,
            last_day,
        })
    }

    pub fn log_id(&self) -> &str {
        &self.log_id
    }

    /// The server writer the log started with (`log/started`); empty once that entry is pruned.
    pub fn server_writer(&self) -> &str {
        &self.server_writer
    }

    /// The copy a new log covers from 0 (`log/started.covers_copy`), if any.
    pub fn covers_copy(&self) -> Option<&str> {
        self.covers_copy.as_deref()
    }

    pub fn last_n(&self) -> i64 {
        self.last_n
    }

    /// The numbers after `n`, in order, without the voided ones and without the `void` lines.
    fn numbers_after(&self, n: i64) -> impl Iterator<Item = &SlimEntry> {
        self.entries
            .iter()
            .filter(move |e| e.n > n)
            .filter(|e| !(e.owner == Owner::Log && e.kind == "void"))
            .filter(|e| !self.voided.iter().any(|(a, b)| *a <= e.n && e.n <= *b))
    }

    /// The whole entries after `n`, in order, without the voided ones and without the `void` lines: read from the
    /// files again, so only these are held in memory.
    pub fn after(&self, n: i64) -> Result<Vec<LoggedChange>, StoreError> {
        let wanted: std::collections::HashSet<i64> = self.numbers_after(n).map(|e| e.n).collect();
        let mut out = read_entries_where(&self.dir, |e| wanted.contains(&e.n))?;
        out.sort_by_key(|e| e.n);
        out.dedup_by_key(|e| e.n);
        if out.len() != wanted.len() {
            return Err(StoreError::Internal(format!(
                "change log {} changed while it was read",
                self.log_id
            )));
        }
        Ok(out)
    }

    pub fn covers(&self, place: &Place) -> Coverage {
        // Another log, a place below what pruning left, or one beyond the log's end (a lost tail): the entries after
        // it are not all here.
        if place.log_id != self.log_id || place.n + 1 < self.first_n || place.n > self.last_n {
            return Coverage::OtherLog;
        }
        let entries = self
            .numbers_after(place.n)
            .filter(|e| e.owner != Owner::Log)
            .count();
        Coverage::Covered { entries }
    }
}

impl ChangeLog {
    /// The log a reader read, to append to from its end on.
    pub(in crate::slices) fn from_reader(r: &LogReader) -> ChangeLog {
        ChangeLog::resume(&r.dir, &r.log_id, r.last_n, r.last_at_ms, r.last_day)
    }
}

/// The day of the newest `<YYYY-MM-DD>.jsonl` in `dir`.
fn newest_day_file(dir: &Path) -> Option<Day> {
    std::fs::read_dir(dir)
        .ok()?
        .filter_map(|e| e.ok()?.file_name().into_string().ok())
        .filter_map(|name| Day::parse(name.strip_suffix(".jsonl")?))
        .max()
}

/// Cuts the newest day file of `dir` back to its last `\n` (a torn tail from a power cut). Only the start check does
/// this; a reader never cuts.
pub(in crate::slices) fn cut_torn_tail(dir: &Path) -> std::io::Result<()> {
    let Some(day) = newest_day_file(dir) else {
        return Ok(());
    };
    let mut file = OpenOptions::new()
        .read(true)
        .write(true)
        .open(dir.join(format!("{day}.jsonl")))?;
    cut_to_last_newline(&mut file)?;
    Ok(())
}

/// A copy's place: its `change_log_state` row, or `n` 0 of the log whose `log/started` names it in `covers_copy`.
pub fn place_of_copy(copy: &Path, reader: &LogReader) -> Result<Option<Place>, StoreError> {
    if let Some(place) = stored_place(copy)? {
        return Ok(Some(place));
    }
    let name = copy.file_name().and_then(|n| n.to_str());
    if name.is_some() && name == reader.covers_copy() {
        return Ok(Some(Place {
            log_id: reader.log_id().to_string(),
            n: 0,
        }));
    }
    Ok(None)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::slices::db::Store;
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
        assert_eq!(
            crate::slices::db::meta_get(&s.lock(), "sneak").unwrap(),
            None
        );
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
        assert_eq!(crate::slices::db::meta_get(&s.lock(), "a").unwrap(), None);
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
        assert_eq!(crate::slices::db::meta_get(&s.lock(), "a").unwrap(), None);
        // The void cannot be written now either (it was tried at once and failed).
        assert!(s.lock().log_mut().unwrap().has_pending_void());
        s.lock().log_mut().unwrap().fail_next_appends = 1;
        assert!(logged_write(&s, "b", T0).is_err());
        assert_eq!(crate::slices::db::meta_get(&s.lock(), "b").unwrap(), None);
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
        crate::slices::db::seams::with_connection(&s, |c| {
            c.execute("DELETE FROM change_log_state", [])
        })
        .unwrap();
        s.lock().fail_next_commit_for_tests_void_only();
        assert!(logged_write(&s, "a", T0).is_err());
        assert_eq!(crate::slices::db::meta_get(&s.lock(), "a").unwrap(), None);
        assert!(s.lock().log_mut().unwrap().has_pending_void());
        crate::slices::db::seams::with_connection(&s, |c| {
            c.execute(
                "INSERT INTO change_log_state (id, log_id, n) VALUES (1, ?1, ?2)",
                rusqlite::params![log_id, n],
            )
        })
        .unwrap();
        // Refused while the void cannot be written.
        s.lock().log_mut().unwrap().fail_next_appends = 1;
        assert!(logged_write(&s, "b", T0).is_err());
        assert_eq!(crate::slices::db::meta_get(&s.lock(), "b").unwrap(), None);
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
        drop(crate::slices::db::VoidOnDrop {
            log,
            range: Some((numbers[0], numbers[0])),
            now_ms: T0,
        });
        drop(l);
        let e = entries(&s);
        assert_eq!(e.last().unwrap().kind, "void");
        assert_eq!(e.last().unwrap().body, json!({"from": 2, "to": 2}));
    }

    /// A JSON value nested `depth` deep (objects in objects).
    fn nested(depth: usize) -> serde_json::Value {
        let mut v = json!(1);
        for _ in 0..depth {
            v = json!({ "a": v });
        }
        v
    }

    #[test]
    fn an_entry_the_reader_could_not_read_back_is_refused_unwritten() {
        let (s, dir) = store("toodeep");
        logged_write(&s, "a", T0).unwrap();
        // Parses as a request body (under serde_json's 128), but not once wrapped in the entry's line.
        let r = s.lock().write(T0, |tx| {
            tx.execute("INSERT INTO meta (key, value) VALUES ('deep', '1')", [])?;
            let deep = Change {
                owner: Owner::Records,
                kind: "versions",
                by: "test:1".into(),
                body: json!({"records": [{"data": nested(126)}]}),
            };
            Ok::<_, StoreError>(((), vec![deep]))
        });
        assert!(r.is_err());
        let found: Option<String> = s
            .lock()
            .query_row("SELECT value FROM meta WHERE key = 'deep'", [], |r| {
                r.get(0)
            })
            .ok();
        assert_eq!(found, None, "nothing committed");
        // The log stays readable and its numbers stay whole.
        logged_write(&s, "b", T0).unwrap();
        let log_id = s.lock().log_mut().unwrap().log_id.clone();
        let reader = LogReader::open_current(&dir.join("changes"), &log_id).unwrap();
        let ns: Vec<i64> = reader.after(0).unwrap().iter().map(|e| e.n).collect();
        assert_eq!(ns, [1, 2, 3]);
        assert_eq!(state_n(&s), 3);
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
            let path = f.unwrap().path();
            if path.extension().is_none_or(|x| x != "jsonl") {
                continue;
            }
            let text = std::fs::read_to_string(path).unwrap();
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
            .filter(|n| n.ends_with(".jsonl"))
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
    fn replay_on_a_serving_store_is_refused() {
        let (s, _dir) = store("replay-refused");
        let before = (state_n(&s), entries(&s).len());
        let mut l = s.lock();
        let replayed = l.commit_replayed(99, |tx| {
            tx.execute("INSERT INTO meta (key, value) VALUES ('r', '1')", [])?;
            Ok::<_, StoreError>(())
        });
        assert!(
            matches!(&replayed, Err(StoreError::Internal(m)) if m == "replay outside a restore"),
            "{replayed:?}"
        );
        assert!(l.advance_to_log_end().is_err());
        assert!(l.void_uncommitted(1, 1, T0).is_err());
        assert_eq!(crate::slices::db::meta_get(&l, "r").unwrap(), None);
        drop(l);
        assert_eq!((state_n(&s), entries(&s).len()), before);
    }

    #[test]
    fn replay_sets_n_and_appends_nothing() {
        let (s, _dir) = store("replay");
        let before = entries(&s).len();
        let mut l = s.lock();
        l.allow_replay_for_tests();
        l.commit_replayed(7, |tx| {
            tx.execute(
                "INSERT INTO meta (key, value) VALUES ('r', ?1)",
                params!["1"],
            )?;
            Ok::<_, StoreError>(())
        })
        .unwrap();
        drop(l);
        assert_eq!(state_n(&s), 7);
        assert_eq!(entries(&s).len(), before);
        assert_eq!(
            crate::slices::db::meta_get(&s.lock(), "r").unwrap(),
            Some("1".into())
        );
    }
}

#[cfg(test)]
mod start_tests {
    use super::*;
    use crate::slices::db::seams::with_connection;
    use crate::slices::db::{Store, StoreError};

    fn temp_dir(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!(
            "workoutd-start-{name}-{}-{}",
            std::process::id(),
            crate::ids::random_hex(4)
        ));
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    fn open(dir: &Path) -> Store {
        Store::open_for_server(
            &dir.join("workout.db"),
            &dir.join("backup"),
            &dir.join("changes"),
            "2026-12-30",
        )
        .unwrap()
    }

    fn state(s: &Store) -> (String, i64) {
        with_connection(s, |c| {
            c.query_row(
                "SELECT log_id, n FROM change_log_state WHERE id = 1",
                [],
                |r| Ok((r.get(0)?, r.get(1)?)),
            )
            .unwrap()
        })
    }

    fn newest_file(log_dir: &Path) -> PathBuf {
        let mut files: Vec<PathBuf> = std::fs::read_dir(log_dir)
            .unwrap()
            .map(|e| e.unwrap().path())
            .filter(|p| p.extension().is_some_and(|x| x == "jsonl"))
            .collect();
        files.sort();
        files.pop().unwrap()
    }

    fn line(n: i64, kind: &str, body: Value) -> String {
        let e = LoggedChange {
            n,
            at_ms: 1,
            by: "test".into(),
            owner: if kind == "void" || kind == "started" {
                Owner::Log
            } else {
                Owner::Records
            },
            kind: kind.into(),
            body,
        };
        format!("{}\n", serde_json::to_string(&e).unwrap())
    }

    fn append_raw(path: &Path, text: &str) {
        let mut f = OpenOptions::new().append(true).open(path).unwrap();
        f.write_all(text.as_bytes()).unwrap();
    }

    fn folders(dir: &Path) -> usize {
        std::fs::read_dir(dir.join("changes")).unwrap().count()
    }

    #[test]
    fn an_entry_ahead_of_the_database_is_void_at_start() {
        let dir = temp_dir("ahead");
        let (id, n) = state(&open(&dir));
        let log = dir.join("changes").join(&id);
        append_raw(&newest_file(&log), &line(n + 1, "versions", json!({})));
        let s = open(&dir);
        let entries = read_dir_entries(&log).unwrap();
        let last = entries.last().unwrap();
        assert_eq!(last.kind, "void");
        assert_eq!(last.body, json!({"from": n + 1, "to": n + 1}));
        assert_eq!(state(&s), (id, last.n));
        // A second start finds nothing more to void.
        drop(s);
        let s = open(&dir);
        assert_eq!(read_dir_entries(&log).unwrap().len(), entries.len());
        drop(s);
    }

    #[test]
    fn an_interrupted_log_start_does_not_block_the_next_start() {
        let dir = temp_dir("interrupted");
        let changes = dir.join("changes");
        // A power cut between the folder and its GENERATION, and one after GENERATION before the rename.
        std::fs::create_dir_all(changes.join(format!("{STARTING_PREFIX}{}", "a".repeat(32))))
            .unwrap();
        let half = changes.join(format!("{STARTING_PREFIX}{}", "b".repeat(32)));
        std::fs::create_dir_all(&half).unwrap();
        std::fs::write(half.join(GENERATION_FILE), "9\n").unwrap();
        let s = open(&dir);
        let (id, _) = state(&s);
        assert_eq!(
            generation_of(&changes.join(&id)).unwrap(),
            1,
            "the leftovers are not logs"
        );
        let names: Vec<String> = std::fs::read_dir(&changes)
            .unwrap()
            .map(|e| e.unwrap().file_name().into_string().unwrap())
            .collect();
        assert_eq!(
            names,
            std::slice::from_ref(&id),
            "the leftovers are removed"
        );
        assert_eq!(newest_log(&changes).unwrap(), Some(id));
    }

    #[test]
    fn a_server_beside_an_unreadable_folder_starts_and_names_it() {
        let dir = temp_dir("quarantine");
        let changes = dir.join("changes");
        std::fs::create_dir_all(changes.join("c".repeat(32))).unwrap();
        let s = open(&dir);
        let (id, n) = state(&s);
        assert_eq!(n, 1);
        let entries = read_dir_entries(&changes.join(&id)).unwrap();
        assert_eq!(entries[0].body["unreadable"], json!(["c".repeat(32)]));
        // It takes writes.
        let now = crate::clock::Clock::now_ms(&crate::clock::SystemClock);
        crate::slices::db::seams::logged_execute_now(
            &s,
            now,
            "INSERT INTO meta (key, value) VALUES ('q', '1')",
        )
        .unwrap();
        assert_eq!(state(&s).1, 2);
    }

    #[test]
    fn a_listing_entry_error_at_start_still_starts_and_makes_the_order_unknown() {
        let dir = temp_dir("listing");
        let changes = dir.join("changes");
        // An older log, then a new database (a start that needs a new log) while one entry cannot be read.
        ChangeLog::start_new(&changes, "w", None, "new database", T0).unwrap();
        FAIL_LISTING_ENTRY.with(|f| f.set(true));
        let s = open(&dir);
        let (id, n) = state(&s);
        assert_eq!(n, 1, "the server started");
        let folder = changes.join(&id);
        assert!(generation_file(&folder).unwrap().incomplete_listing);
        assert_eq!(
            read_dir_entries(&folder).unwrap()[0].body["incomplete_listing"],
            json!(true)
        );
        // A restore that needs the order refuses (no log covers the copy).
        let err = newest_log(&changes).unwrap_err().to_string();
        assert!(err.contains("listed whole"), "{err}");
    }

    #[test]
    fn a_server_store_without_its_log_refuses_a_logged_write() {
        let dir = temp_dir("nolog");
        let s = open(&dir);
        s.lock().detach_log_for_tests();
        let now = crate::clock::Clock::now_ms(&crate::clock::SystemClock);
        let r = crate::slices::db::seams::logged_execute_now(
            &s,
            now,
            "INSERT INTO meta (key, value) VALUES ('u', '1')",
        );
        assert!(r.is_err(), "{r:?}");
        assert_eq!(crate::slices::db::meta_get(&s.lock(), "u").unwrap(), None);
    }

    #[cfg(unix)]
    #[test]
    fn a_full_disk_at_start_serves_with_a_pending_void() {
        use std::os::unix::fs::PermissionsExt;
        let dir = temp_dir("fullstart");
        let (id, n) = state(&open(&dir));
        let log = dir.join("changes").join(&id);
        let file = newest_file(&log);
        append_raw(&file, &line(n + 1, "versions", json!({})));
        // Nothing can be written in the log: the start's void fails.
        let mode = |p: &Path, m: u32| {
            std::fs::set_permissions(p, std::fs::Permissions::from_mode(m)).unwrap()
        };
        mode(&file, 0o400);
        mode(&log, 0o500);
        let s = open(&dir);
        assert_eq!(state(&s), (id.clone(), n), "the state row stays");
        assert!(s.lock().log_mut().unwrap().has_pending_void());
        // Reads work; a logged write fails while the void cannot be written.
        assert!(s.db_id().is_ok());
        let now = crate::clock::Clock::now_ms(&crate::clock::SystemClock);
        let sql = "INSERT INTO meta (key, value) VALUES ('f', '1')";
        assert!(crate::slices::db::seams::logged_execute_now(&s, now, sql).is_err());
        mode(&log, 0o700);
        mode(&file, 0o600);
        // Writable again: the void goes first, then the write.
        crate::slices::db::seams::logged_execute_now(&s, now, sql).unwrap();
        let entries = read_dir_entries(&log).unwrap();
        let void = entries.iter().find(|e| e.kind == "void").unwrap();
        assert_eq!(void.body["from"], json!(n + 1));
        assert_eq!(state(&s).1, entries.last().unwrap().n);
        assert!(LogReader::open_current(&dir.join("changes"), &id).is_ok());
    }

    #[test]
    fn a_torn_tail_is_cut_at_start() {
        let dir = temp_dir("torn");
        let (id, _) = state(&open(&dir));
        let file = newest_file(&dir.join("changes").join(&id));
        append_raw(&file, "{\"n\": 2, \"at_");
        drop(open(&dir));
        let text = std::fs::read_to_string(&file).unwrap();
        assert!(text.ends_with('\n'));
        assert_eq!(text.lines().count(), 1);
    }

    #[test]
    fn a_database_without_state_starts_a_new_log() {
        let dir = temp_dir("nostate");
        let s = open(&dir);
        let (first, _) = state(&s);
        with_connection(&s, |c| c.execute("DELETE FROM change_log_state", [])).unwrap();
        drop(s);
        let s = open(&dir);
        let (second, n) = state(&s);
        assert_ne!(first, second);
        assert_eq!(n, 1);
        assert_eq!(folders(&dir), 2);
        let e = read_dir_entries(&dir.join("changes").join(&second)).unwrap();
        assert_eq!(e[0].kind, "started");
    }

    #[test]
    fn a_log_behind_the_database_starts_a_new_log() {
        let dir = temp_dir("behind");
        let s = open(&dir);
        let (first, _) = state(&s);
        with_connection(&s, |c| c.execute("UPDATE change_log_state SET n = 99", [])).unwrap();
        drop(s);
        let (second, _) = state(&open(&dir));
        assert_ne!(first, second);
        let e = read_dir_entries(&dir.join("changes").join(&second)).unwrap();
        assert_eq!(e[0].body["reason"], json!("log behind the database"));
    }

    #[test]
    fn the_first_start_on_4_covers_the_pre_v4_copy() {
        let dir = temp_dir("prev4");
        let db = dir.join("workout.db");
        {
            let c = rusqlite::Connection::open(&db).unwrap();
            c.execute_batch(concat!(
                include_str!("../../../migrations/0001_init.sql"),
                ";",
                include_str!("../../../migrations/0002_pictures.sql"),
                ";",
                include_str!("../../../migrations/0003_mcp_tokens.sql"),
                ";PRAGMA user_version = 3"
            ))
            .unwrap();
        }
        let s = open(&dir);
        let (id, _) = state(&s);
        let reader = LogReader::open_current(&dir.join("changes"), &id).unwrap();
        assert_eq!(reader.covers_copy(), Some("workout-pre-v4-2026-12-30.db"));
        let copy = dir.join("backup").join("workout-pre-v4-2026-12-30.db");
        let place = place_of_copy(&copy, &reader).unwrap().unwrap();
        assert_eq!(place, Place { log_id: id, n: 0 });
        assert!(matches!(
            reader.covers(&place),
            Coverage::Covered { entries: 0 }
        ));
    }

    /// A log folder written by hand.
    fn hand_log(name: &str, files: &[(&str, &str)]) -> (PathBuf, String) {
        let changes = temp_dir(name).join("changes");
        let id = "ab".repeat(16);
        let log = changes.join(&id);
        std::fs::create_dir_all(&log).unwrap();
        for (file, text) in files {
            std::fs::write(log.join(file), text).unwrap();
        }
        (changes, id)
    }

    fn started() -> String {
        line(
            1,
            "started",
            json!({"server_writer": "w", "covers_copy": null, "reason": "new database"}),
        )
    }

    /// A daily backup in `backups` for `day`, holding `place` in `change_log_state` (none: a copy from before v4).
    fn fake_backup(backups: &Path, day: &str, place: Option<(&str, i64)>) {
        std::fs::create_dir_all(backups).unwrap();
        let c = rusqlite::Connection::open(backups.join(format!("workout-{day}.db"))).unwrap();
        c.execute_batch("CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT)")
            .unwrap();
        if let Some((log, n)) = place {
            c.execute_batch(
                "CREATE TABLE change_log_state (id INTEGER PRIMARY KEY, log_id TEXT, n INTEGER)",
            )
            .unwrap();
            c.execute(
                "INSERT INTO change_log_state (id, log_id, n) VALUES (1, ?1, ?2)",
                rusqlite::params![log, n],
            )
            .unwrap();
        }
    }

    /// A log `log` in `changes` with one day file per `(day, first n, last n)`; n 1 is `started`.
    fn fake_log(changes: &Path, log: &str, files: &[(&str, i64, i64)]) {
        let dir = changes.join(log);
        std::fs::create_dir_all(&dir).unwrap();
        for (day, first, last) in files {
            let mut text = String::new();
            for n in *first..=*last {
                let e = LoggedChange {
                    n,
                    at_ms: T0,
                    by: "test:1".into(),
                    owner: if n == 1 { Owner::Log } else { Owner::Records },
                    kind: if n == 1 {
                        "started".into()
                    } else {
                        "versions".into()
                    },
                    body: if n == 1 {
                        json!({"server_writer": "s".repeat(32)})
                    } else {
                        json!({"records": []})
                    },
                };
                text.push_str(&format!("{}\n", serde_json::to_string(&e).unwrap()));
            }
            std::fs::write(dir.join(format!("{day}.jsonl")), text).unwrap();
        }
    }

    fn day_files(changes: &Path, log: &str) -> Vec<String> {
        let mut v: Vec<String> = std::fs::read_dir(changes.join(log))
            .unwrap()
            .map(|e| e.unwrap().file_name().into_string().unwrap())
            .collect();
        v.sort();
        v
    }

    const LOG: &str = "1111111111111111";
    const T0: i64 = 1_798_106_400_000;

    fn four_days(name: &str) -> (PathBuf, PathBuf, PathBuf) {
        let dir = temp_dir(name);
        let (changes, backups) = (dir.join("changes"), dir.join("backup"));
        fake_log(
            &changes,
            LOG,
            &[
                ("2026-12-20", 1, 3),
                ("2026-12-21", 4, 6),
                ("2026-12-22", 7, 9),
                ("2026-12-23", 10, 10),
            ],
        );
        (dir, changes, backups)
    }

    #[test]
    fn prune_keeps_every_file_after_the_oldest_backups_place() {
        let (_dir, changes, backups) = four_days("prune-after");
        fake_backup(&backups, "2026-12-21", Some((LOG, 5)));
        fake_backup(&backups, "2026-12-22", Some((LOG, 8)));
        assert_eq!(prune(&changes, &backups, LOG, "2026-12-23").unwrap(), 1);
        assert_eq!(
            day_files(&changes, LOG),
            ["2026-12-21.jsonl", "2026-12-22.jsonl", "2026-12-23.jsonl"]
        );
        // The pruned log still reads, and still covers the oldest backup.
        let r = LogReader::open_current(&changes, LOG).unwrap();
        let place = Place {
            log_id: LOG.into(),
            n: 5,
        };
        assert_eq!(r.covers(&place), Coverage::Covered { entries: 5 });
        assert_eq!(r.last_n(), 10);
    }

    #[test]
    fn a_place_beyond_the_logs_end_is_not_covered() {
        let (_dir, changes, _backups) = four_days("beyond");
        let r = LogReader::open_current(&changes, LOG).unwrap();
        let at_end = Place {
            log_id: LOG.into(),
            n: 10,
        };
        assert_eq!(r.covers(&at_end), Coverage::Covered { entries: 0 });
        let beyond = Place {
            log_id: LOG.into(),
            n: 11,
        };
        assert_eq!(r.covers(&beyond), Coverage::OtherLog);
    }

    #[test]
    fn the_newest_log_is_the_highest_generation_even_when_the_clock_stepped_back() {
        let dir = temp_dir("generation");
        let changes = dir.join("changes");
        let first =
            ChangeLog::start_new(&changes, "w", None, "new database", T0 + 1_000_000).unwrap();
        // The clock stepped back an hour before the second log started.
        let second = ChangeLog::start_new(&changes, "w", None, "partial restore", T0).unwrap();
        assert_eq!(generation_of(&changes.join(&first.log_id)).unwrap(), 1);
        assert_eq!(generation_of(&changes.join(&second.log_id)).unwrap(), 2);
        assert_eq!(
            newest_log(&changes).unwrap().as_deref(),
            Some(second.log_id.as_str())
        );
    }

    #[test]
    fn a_new_log_beside_an_unreadable_generation_is_numbered_past_it_and_named() {
        let dir = temp_dir("badgen");
        let changes = dir.join("changes");
        ChangeLog::start_new(&changes, "w", None, "new database", T0).unwrap();
        let other = changes.join("3333333333333333");
        std::fs::create_dir_all(&other).unwrap();
        std::fs::write(other.join(GENERATION_FILE), "x\n").unwrap();
        let log = ChangeLog::start_new(&changes, "w", None, "partial restore", T0).unwrap();
        let folder = changes.join(log.log_id());
        assert_eq!(
            generation_file(&folder).unwrap(),
            GenerationFile {
                generation: 2,
                unreadable: vec!["3333333333333333".to_string()],
                incomplete_listing: false,
            }
        );
        let started = &read_dir_entries(&folder).unwrap()[0];
        assert_eq!(started.body["unreadable"], json!(["3333333333333333"]));
        // The order of logs stays unknown while that folder is there.
        assert!(newest_log(&changes).is_err());
    }

    #[test]
    fn a_folder_repaired_after_a_log_was_numbered_past_it_keeps_the_order_unknown() {
        let dir = temp_dir("repaired");
        let changes = dir.join("changes");
        let first = ChangeLog::start_new(&changes, "w", None, "new database", T0).unwrap();
        let first_dir = changes.join(first.log_id());
        let gen_file = first_dir.join(GENERATION_FILE);
        let kept = std::fs::read(&gen_file).unwrap();
        std::fs::remove_file(&gen_file).unwrap();
        let second = ChangeLog::start_new(&changes, "w", None, "log damaged", T0).unwrap();
        assert_eq!(generation_of(&changes.join(second.log_id())).unwrap(), 1);
        // Brought back with generation 1: the two now share it, and the second names the first anyway.
        std::fs::write(&gen_file, kept).unwrap();
        let err = newest_log(&changes).unwrap_err().to_string();
        assert!(
            err.contains("same generation") || err.contains(first.log_id()),
            "{err}"
        );
        // Brought back with a higher number: the second still names it.
        std::fs::write(&gen_file, "7\n").unwrap();
        let err = newest_log(&changes).unwrap_err().to_string();
        assert!(err.contains(first.log_id()), "{err}");
    }

    #[test]
    fn an_empty_log_folder_makes_the_newest_log_unknown() {
        let dir = temp_dir("emptylog");
        let changes = dir.join("changes");
        ChangeLog::start_new(&changes, "w", None, "new database", T0).unwrap();
        let empty = changes.join("2222222222222222");
        std::fs::create_dir_all(&empty).unwrap();
        std::fs::write(empty.join(GENERATION_FILE), "9\n").unwrap();
        assert!(newest_log(&changes).is_err());
    }

    #[test]
    fn an_unreadable_entry_makes_the_newest_log_unknown() {
        let dir = temp_dir("badentry");
        let changes = dir.join("changes");
        let log = ChangeLog::start_new(&changes, "w", None, "new database", T0).unwrap();
        let path = changes.join(&log.log_id).join("2026-12-24.jsonl");
        let mut f = std::fs::OpenOptions::new()
            .append(true)
            .open(&path)
            .unwrap();
        std::io::Write::write_all(&mut f, b"not json\n").unwrap();
        std::io::Write::write_all(&mut f, b"{}\n").unwrap();
        assert!(newest_log(&changes).is_err());
    }

    #[test]
    fn duplicate_or_missing_generations_make_the_newest_log_unknown() {
        let dir = temp_dir("dupgen");
        let changes = dir.join("changes");
        let a = ChangeLog::start_new(&changes, "w", None, "new database", T0).unwrap();
        let b = ChangeLog::start_new(&changes, "w", None, "partial restore", T0).unwrap();
        std::fs::write(changes.join(&b.log_id).join(GENERATION_FILE), "1\n").unwrap();
        assert!(newest_log(&changes).is_err());
        std::fs::remove_file(changes.join(&a.log_id).join(GENERATION_FILE)).unwrap();
        assert!(newest_log(&changes).is_err());
    }

    #[test]
    fn prune_removes_a_file_all_at_or_below_it() {
        let (_dir, changes, backups) = four_days("prune-at");
        fake_backup(&backups, "2026-12-22", Some((LOG, 6)));
        assert_eq!(prune(&changes, &backups, LOG, "2026-12-23").unwrap(), 2);
        assert_eq!(
            day_files(&changes, LOG),
            ["2026-12-22.jsonl", "2026-12-23.jsonl"]
        );
        let r = LogReader::open_current(&changes, LOG).unwrap();
        let ns: Vec<i64> = r.after(6).unwrap().iter().map(|e| e.n).collect();
        assert_eq!(ns, [7, 8, 9, 10]);
        // A copy below what is left is not covered.
        let old = Place {
            log_id: LOG.into(),
            n: 2,
        };
        assert_eq!(r.covers(&old), Coverage::OtherLog);
    }

    #[test]
    fn prune_keeps_todays_file() {
        let (_dir, changes, backups) = four_days("prune-today");
        fake_backup(&backups, "2026-12-23", Some((LOG, 10)));
        assert_eq!(prune(&changes, &backups, LOG, "2026-12-23").unwrap(), 3);
        assert_eq!(day_files(&changes, LOG), ["2026-12-23.jsonl"]);
        let r = LogReader::open_current(&changes, LOG).unwrap();
        assert_eq!(r.last_n(), 10);
        assert!(r.after(10).unwrap().is_empty());
    }

    #[test]
    fn prune_removes_folders_of_other_logs_no_backup_names() {
        let (_dir, changes, backups) = four_days("prune-other");
        fake_log(&changes, "2222222222222222", &[("2026-12-10", 1, 2)]);
        fake_log(&changes, "3333333333333333", &[("2026-12-12", 1, 2)]);
        for (log, g) in [("2222222222222222", 1), ("3333333333333333", 2)] {
            std::fs::write(changes.join(log).join(GENERATION_FILE), format!("{g}\n")).unwrap();
        }
        fake_backup(&backups, "2026-12-11", Some(("2222222222222222", 2)));
        prune(&changes, &backups, LOG, "2026-12-23").unwrap();
        assert!(changes.join("2222222222222222").exists());
        assert!(!changes.join("3333333333333333").exists());
        assert!(changes.join(LOG).exists());
    }

    #[test]
    fn prune_never_removes_a_quarantined_folder() {
        let (_dir, changes, backups) = four_days("prune-quarantine");
        fake_backup(&backups, "2026-12-23", Some((LOG, 10)));
        // One with no generation at all, one named unreadable by the current log (now readable again), and an
        // interrupted start.
        fake_log(&changes, "4444444444444444", &[("2026-12-12", 1, 2)]);
        fake_log(&changes, "5555555555555555", &[("2026-12-12", 1, 2)]);
        std::fs::write(
            changes.join("5555555555555555").join(GENERATION_FILE),
            "1\n",
        )
        .unwrap();
        std::fs::write(
            changes.join(LOG).join(GENERATION_FILE),
            "2\nunreadable 5555555555555555\n",
        )
        .unwrap();
        std::fs::create_dir_all(changes.join(format!("{STARTING_PREFIX}{}", "6".repeat(32))))
            .unwrap();
        prune(&changes, &backups, LOG, "2026-12-23").unwrap();
        assert!(changes.join("4444444444444444").exists());
        assert!(changes.join("5555555555555555").exists());
        assert!(
            !changes
                .join(format!("{STARTING_PREFIX}{}", "6".repeat(32)))
                .exists()
        );
    }

    #[test]
    fn prune_without_any_placed_backup_keeps_8_days() {
        let dir = temp_dir("prune-8");
        let (changes, backups) = (dir.join("changes"), dir.join("backup"));
        fake_log(
            &changes,
            LOG,
            &[
                ("2026-12-01", 1, 2),
                ("2026-12-15", 3, 4),
                ("2026-12-16", 5, 6),
                ("2026-12-23", 7, 8),
            ],
        );
        // A copy from before the log: no place.
        fake_backup(&backups, "2026-12-22", None);
        assert_eq!(prune(&changes, &backups, LOG, "2026-12-23").unwrap(), 2);
        assert_eq!(
            day_files(&changes, LOG),
            ["2026-12-16.jsonl", "2026-12-23.jsonl"]
        );
        // Nothing a backup could start from is lost: the log still reads.
        LogReader::open_current(&changes, LOG).unwrap();
    }

    #[test]
    fn the_reader_skips_a_partial_last_line_without_cutting_it() {
        let text = format!("{}{}{{\"n\": 3", started(), line(2, "versions", json!({})));
        let (changes, id) = hand_log("partial", &[("2026-12-30.jsonl", &text)]);
        let file = changes.join(&id).join("2026-12-30.jsonl");
        let before = std::fs::metadata(&file).unwrap().len();
        let reader = LogReader::open_current(&changes, &id).unwrap();
        assert_eq!(reader.last_n(), 2);
        assert_eq!(std::fs::metadata(&file).unwrap().len(), before);
    }

    #[test]
    fn the_reader_sorts_by_n_and_refuses_a_duplicate() {
        // A later number in an earlier-named file: sorted by n all the same.
        let early = format!("{}{}", started(), line(3, "versions", json!({"x": 3})));
        let late = line(2, "versions", json!({"x": 2}));
        let (changes, id) = hand_log(
            "sorted",
            &[("2026-12-29.jsonl", &early), ("2026-12-30.jsonl", &late)],
        );
        let reader = LogReader::open_current(&changes, &id).unwrap();
        let ns: Vec<i64> = reader.after(0).unwrap().iter().map(|e| e.n).collect();
        assert_eq!(ns, [1, 2, 3]);
        let twice = format!(
            "{}{}{}",
            started(),
            line(2, "versions", json!({})),
            line(2, "versions", json!({}))
        );
        let (changes, id) = hand_log("duplicate", &[("2026-12-30.jsonl", &twice)]);
        assert!(matches!(
            LogReader::open_current(&changes, &id),
            Err(StoreError::Internal(m)) if m.contains("damaged at 2")
        ));
    }

    #[test]
    fn the_reader_refuses_a_gap_no_void_explains() {
        let text = format!("{}{}", started(), line(3, "versions", json!({})));
        let (changes, id) = hand_log("gap", &[("2026-12-30.jsonl", &text)]);
        assert!(matches!(
            LogReader::open_current(&changes, &id),
            Err(StoreError::Internal(m)) if m.contains("damaged at 2")
        ));
    }

    #[test]
    fn the_reader_leaves_out_void_ranges() {
        let text = format!(
            "{}{}{}{}",
            started(),
            line(2, "versions", json!({"x": 2})),
            line(4, "void", json!({"from": 2, "to": 3})),
            line(5, "versions", json!({"x": 5}))
        );
        let (changes, id) = hand_log("voided", &[("2026-12-30.jsonl", &text)]);
        let reader = LogReader::open_current(&changes, &id).unwrap();
        let ns: Vec<i64> = reader.after(0).unwrap().iter().map(|e| e.n).collect();
        assert_eq!(ns, [1, 5]);
        assert_eq!(reader.last_n(), 5);
        assert_eq!(reader.server_writer(), "w");
    }
}
