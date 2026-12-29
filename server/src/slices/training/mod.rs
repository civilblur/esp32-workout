//! Training views and commands (spec "Tools"): typed reads of the training records and the changes an assistant
//! makes to them. No tables: every read goes through `records`, every write through `records.edit` with the caller's
//! credential, so the conflict rule, the content rules and "never lose a logged set" hold for each (P1, Y3, W41).
//!
//! A create derives its record id from the caller's `request_id` (`model::created_id`), so a retried call stores
//! once; a stored id is a repeat only with the same content within `RETRY_WINDOW_MS`, else `request_id_used`.

mod commands;
mod model;
mod views;

pub use model::{DAY_SLACK, RETRY_WINDOW_MS};
pub use views::{
    ExerciseView, ItemView, RotationView, RoutineView, RoutinesView, SessionDetail, SessionView,
    SetView, SettingsView,
};

use crate::clock::Clock;
use crate::protocol::PulledRecord;
use crate::protocol::WebWrite;
use crate::slices::db::{Credential, StoreError};
use crate::slices::records::{Records, RecordsView, Refusal, WriteError};
use serde::{Deserialize, Serialize};
use std::sync::Arc;

/// Log one set now (`log_set`).
#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct LogSet {
    pub request_id: String,
    pub exercise_id: String,
    pub weight_g: i64,
    pub reps: i64,
    #[serde(default)]
    pub day: Option<String>,
    #[serde(default)]
    pub routine_id: Option<String>,
    #[serde(default)]
    pub variant: Option<i64>,
}

#[derive(Debug, Clone, Serialize, PartialEq, Eq)]
pub struct Logged {
    pub session_id: String,
    pub set_id: String,
    pub set_no: i64,
    pub started_session: bool,
    pub repeated: bool,
    pub change_no: i64,
}

/// Correct a logged set (`correct_set`): the old one is hidden, a new one corrects it (W41).
#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct CorrectSet {
    pub request_id: String,
    pub set_id: String,
    pub base_change_no: i64,
    pub weight_g: i64,
    pub reps: i64,
}

#[derive(Debug, Clone, Serialize, PartialEq, Eq)]
pub struct Corrected {
    pub hidden_set_id: String,
    pub set_id: String,
    pub repeated: bool,
    pub change_no: i64,
}

/// Hide or show an exercise, routine, session or set (`set_hidden`).
#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct SetHidden {
    pub kind: String,
    pub id: String,
    pub hidden: bool,
    pub base_change_no: i64,
}

#[derive(Debug, Clone, Serialize, PartialEq, Eq)]
pub struct HiddenSaved {
    pub id: String,
    pub hidden: bool,
    pub change_no: i64,
}

/// A saved exercise or routine.
#[derive(Debug, Clone, Serialize, PartialEq, Eq)]
pub struct Saved {
    pub id: String,
    pub repeated: bool,
    pub change_no: i64,
}

/// Make or change an exercise (`save_exercise`): `id` to change a stored one, or `request_id` to make a new one
/// (exactly one). Given fields replace, the rest stay as stored; `short`, `dumbbells` and `how` take `null` to clear.
#[derive(Debug, Clone, Default, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct ExerciseEdit {
    #[serde(default)]
    pub id: Option<String>,
    #[serde(default)]
    pub request_id: Option<String>,
    pub base_change_no: i64,
    #[serde(default)]
    pub name: Option<String>,
    #[serde(default, deserialize_with = "model::nullable")]
    pub short: Option<Option<String>>,
    #[serde(default)]
    pub primary: Option<String>,
    #[serde(default)]
    pub secondary: Option<Vec<String>>,
    #[serde(default)]
    pub equipment: Option<String>,
    #[serde(default, deserialize_with = "model::nullable")]
    pub dumbbells: Option<Option<i64>>,
    #[serde(default)]
    pub weight_g: Option<i64>,
    #[serde(default)]
    pub sets: Option<i64>,
    #[serde(default)]
    pub reps: Option<i64>,
    #[serde(default)]
    pub rest_s: Option<i64>,
    #[serde(default)]
    pub note: Option<String>,
    #[serde(default, deserialize_with = "model::nullable")]
    pub how: Option<Option<String>>,
}

/// Make or change a routine (`save_routine`), as `ExerciseEdit`. `items` are `{"exercise_id","sets","reps","rest_s"}`
/// or `{"variant_block":true}`; `variants` lists of exercise items. An item keeps the unknown keys of the stored item
/// at its place when that names the same exercise; empty variants are dropped.
#[derive(Debug, Clone, Default, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct RoutineEdit {
    #[serde(default)]
    pub id: Option<String>,
    #[serde(default)]
    pub request_id: Option<String>,
    pub base_change_no: i64,
    #[serde(default)]
    pub name: Option<String>,
    #[serde(default, deserialize_with = "model::nullable")]
    pub short: Option<Option<String>>,
    #[serde(default, rename = "type")]
    pub kind: Option<String>,
    #[serde(default)]
    pub note: Option<String>,
    #[serde(default)]
    pub items: Option<Vec<serde_json::Value>>,
    #[serde(default)]
    pub variants: Option<Vec<Vec<serde_json::Value>>>,
}

/// The rotation's routines in order (`save_rotation`).
#[derive(Debug, Clone, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct RotationEdit {
    pub routine_ids: Vec<String>,
    pub base_change_no: i64,
}

#[derive(Debug, Clone, Serialize, PartialEq, Eq)]
pub struct RotationSaved {
    pub id: String,
    pub change_no: i64,
}

/// Which sessions `sessions` lists: by `day`, newest first, at most `limit` (1–100, 20).
#[derive(Debug, Clone, Default, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct SessionQuery {
    #[serde(default)]
    pub from_day: Option<String>,
    #[serde(default)]
    pub to_day: Option<String>,
    #[serde(default)]
    pub limit: Option<i64>,
}

#[derive(Debug)]
pub enum CommandError {
    /// The call does not fit a rule: `code` (`bad_set`, `bad_day`, `request_id_used`, …) and words for the assistant.
    Invalid {
        code: &'static str,
        detail: String,
    },
    /// No such record (of that kind).
    NotFound,
    /// The records owner refused the write (stale, the content rules, an ended credential, …).
    Write(WriteError),
    Store(StoreError),
}

/// A command's refusal in words an adapter shows: a code, a detail for the assistant, and the data key a content
/// fault names.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Fault {
    pub code: &'static str,
    pub detail: String,
    pub field: Option<String>,
}

impl CommandError {
    /// The refusal as a `Fault`. A store fault is `internal` (logged here, never shown).
    pub fn fault(self) -> Fault {
        let plain = |code: &'static str, detail: &str| Fault {
            code,
            detail: detail.to_string(),
            field: None,
        };
        match self {
            CommandError::Invalid { code, detail } => Fault {
                code,
                detail,
                field: None,
            },
            CommandError::NotFound => plain("not_found", "no such record (of that kind)"),
            CommandError::Write(WriteError::Invalid(inv)) => Fault {
                code: inv.code,
                detail: inv.detail,
                field: inv.field,
            },
            CommandError::Write(WriteError::Stale { .. }) => plain(
                "stale",
                "the record changed since it was read: read it again",
            ),
            CommandError::Write(WriteError::LoggedRecord { .. }) => plain(
                "logged_record",
                "a logged set or session cannot change: correct the set or hide it",
            ),
            CommandError::Write(WriteError::KindMismatch { .. }) => {
                plain("kind_mismatch", "the id is another kind of record")
            }
            CommandError::Write(WriteError::Unauthorized) => plain(
                "unauthorized",
                "the credential ended (the MCP token was removed)",
            ),
            CommandError::Write(WriteError::Refused(r)) => Fault {
                code: r.code,
                detail: r.detail,
                field: None,
            },
            CommandError::Write(WriteError::Store(e)) | CommandError::Store(e) => {
                eprintln!("internal error: {e}");
                plain("internal", "internal error")
            }
        }
    }
}

impl From<StoreError> for CommandError {
    fn from(e: StoreError) -> Self {
        CommandError::Store(e)
    }
}

fn invalid(code: &'static str, detail: impl Into<String>) -> CommandError {
    CommandError::Invalid {
        code,
        detail: detail.into(),
    }
}

pub struct Training {
    records: Arc<Records>,
    clock: Arc<dyn Clock>,
}

/// Why a plan wrote nothing, carried out of `records.edit`.
enum Fail {
    Refuse(&'static str, String),
    NotFound,
    Store(StoreError),
}

impl From<StoreError> for Fail {
    fn from(e: StoreError) -> Self {
        Fail::Store(e)
    }
}

/// What a plan returns: the versions to write and the answer (its `change_no` filled in after the write).
struct Planned<T> {
    writes: Vec<WebWrite>,
    answer: T,
}

impl Training {
    pub fn new(records: Arc<Records>, clock: Arc<dyn Clock>) -> Training {
        Training { records, clock }
    }

    /// The exercises by name (hidden ones only when asked).
    pub fn exercises(&self, include_hidden: bool) -> Result<Vec<ExerciseView>, StoreError> {
        let [exercises] = self.records.all_of_kinds(["exercise"])?;
        Ok(views::exercises(&exercises, include_hidden))
    }

    /// The routines by name, their items with the exercises' names, and the rotation.
    pub fn routines(&self, include_hidden: bool) -> Result<RoutinesView, StoreError> {
        let [exercises, routines, rotations] = self
            .records
            .all_of_kinds(["exercise", "routine", "rotation"])?;
        Ok(views::routines(
            &exercises,
            &routines,
            &rotations,
            include_hidden,
        ))
    }

    /// The dated sessions, newest first, the running one marked.
    pub fn sessions(&self, q: &SessionQuery) -> Result<Vec<SessionView>, CommandError> {
        let limit = q.limit.unwrap_or(20);
        if !(1..=100).contains(&limit) {
            return Err(invalid("bad_limit", "limit is 1-100"));
        }
        let day = |d: &Option<String>| match d {
            None => Ok(None),
            Some(s) => crate::day::Day::parse(s)
                .map(Some)
                .ok_or_else(|| invalid("bad_day", "a day is YYYY-MM-DD")),
        };
        let (from, to) = (day(&q.from_day)?, day(&q.to_day)?);
        let all = self.load_all()?;
        Ok(views::sessions(
            &all,
            self.clock.now_ms(),
            from,
            to,
            limit as usize,
        ))
    }

    /// One session and its sets by `logged_at_ms`.
    pub fn session(&self, id: &str) -> Result<SessionDetail, CommandError> {
        let all = self.load_all()?;
        views::session(&all, id, self.clock.now_ms()).ok_or(CommandError::NotFound)
    }

    /// The training settings, read as the web reads them.
    pub fn settings(&self) -> Result<SettingsView, StoreError> {
        let [settings] = self.records.all_of_kinds(["settings"])?;
        Ok(views::settings(&settings))
    }

    fn load_all(&self) -> Result<views::All, StoreError> {
        let [exercises, routines, sessions, sets, settings] = self
            .records
            .all_of_kinds(["exercise", "routine", "session", "set", "settings"])?;
        Ok(views::All::new(
            exercises, routines, sessions, sets, settings,
        ))
    }

    pub fn log_set(&self, who: &dyn Credential, cmd: LogSet) -> Result<Logged, CommandError> {
        let now = self.clock.now_ms();
        commands::check_log_set(&cmd, now)?;
        let scope = who.id_scope();
        let (mut logged, stored) =
            self.run(who, |view| commands::plan_log_set(view, &cmd, &scope, now))?;
        if !logged.repeated {
            logged.change_no = change_no_of(&stored, &logged.set_id);
        }
        Ok(logged)
    }

    pub fn correct_set(
        &self,
        who: &dyn Credential,
        cmd: CorrectSet,
    ) -> Result<Corrected, CommandError> {
        let now = self.clock.now_ms();
        commands::check_correct_set(&cmd)?;
        let scope = who.id_scope();
        let (mut done, stored) = self.run(who, |view| {
            commands::plan_correct_set(view, &cmd, &scope, now)
        })?;
        if !done.repeated {
            done.change_no = change_no_of(&stored, &done.set_id);
        }
        Ok(done)
    }

    pub fn set_hidden(
        &self,
        who: &dyn Credential,
        cmd: SetHidden,
    ) -> Result<HiddenSaved, CommandError> {
        commands::check_set_hidden(&cmd)?;
        let (mut saved, stored) = self.run(who, |view| commands::plan_set_hidden(view, &cmd))?;
        if let Some(n) = stored.iter().find(|r| r.record.id == saved.id) {
            saved.change_no = n.change_no;
        }
        Ok(saved)
    }

    pub fn save_exercise(
        &self,
        who: &dyn Credential,
        cmd: ExerciseEdit,
    ) -> Result<Saved, CommandError> {
        let target = commands::check_target(cmd.id.as_deref(), cmd.request_id.as_deref())?;
        let now = self.clock.now_ms();
        let scope = who.id_scope();
        let (saved, stored) = self.run(who, |view| {
            commands::plan_save_exercise(view, &cmd, target, &scope, now)
        })?;
        Ok(with_change_no(saved, &stored))
    }

    pub fn save_routine(
        &self,
        who: &dyn Credential,
        cmd: RoutineEdit,
    ) -> Result<Saved, CommandError> {
        let target = commands::check_target(cmd.id.as_deref(), cmd.request_id.as_deref())?;
        let now = self.clock.now_ms();
        let scope = who.id_scope();
        let (saved, stored) = self.run(who, |view| {
            commands::plan_save_routine(view, &cmd, target, &scope, now)
        })?;
        Ok(with_change_no(saved, &stored))
    }

    pub fn save_rotation(
        &self,
        who: &dyn Credential,
        cmd: RotationEdit,
    ) -> Result<RotationSaved, CommandError> {
        let (mut saved, stored) = self.run(who, |view| commands::plan_save_rotation(view, &cmd))?;
        if let Some(r) = stored.iter().find(|r| r.record.id == saved.id) {
            saved.change_no = r.change_no;
        }
        Ok(saved)
    }

    /// `records.edit` with a plan that answers as well as writes. A refusal, a missing record or a store fault met in
    /// the plan comes back as the command's error.
    fn run<T>(
        &self,
        who: &dyn Credential,
        plan: impl FnOnce(&RecordsView<'_>) -> Result<Planned<T>, Fail>,
    ) -> Result<(T, Vec<PulledRecord>), CommandError> {
        let mut answer = None;
        let mut failed = None;
        let result = self.records.edit(who, |view| match plan(view) {
            Ok(p) => {
                answer = Some(p.answer);
                Ok(p.writes)
            }
            Err(f) => {
                failed = Some(f);
                Err(Refusal {
                    code: "refused",
                    detail: String::new(),
                })
            }
        });
        match (result, failed, answer) {
            (Ok(reply), _, Some(answer)) => Ok((answer, reply.records)),
            (Err(WriteError::Refused(_)), Some(Fail::Refuse(code, detail)), _) => {
                Err(CommandError::Invalid { code, detail })
            }
            (Err(WriteError::Refused(_)), Some(Fail::NotFound), _) => Err(CommandError::NotFound),
            (Err(WriteError::Refused(_)), Some(Fail::Store(e)), _) => Err(CommandError::Store(e)),
            (Err(e), _, _) => Err(CommandError::Write(e)),
            (Ok(_), _, None) => Err(CommandError::Store(StoreError::Internal(
                "a training plan answered nothing".into(),
            ))),
        }
    }
}

/// A saved record's `change_no` from the write's reply (a repeat already holds the stored one).
fn with_change_no(mut saved: Saved, stored: &[PulledRecord]) -> Saved {
    if let Some(r) = stored.iter().find(|r| r.record.id == saved.id) {
        saved.change_no = r.change_no;
    }
    saved
}

fn change_no_of(stored: &[PulledRecord], id: &str) -> i64 {
    stored
        .iter()
        .find(|r| r.record.id == id)
        .map_or(0, |r| r.change_no)
}

#[cfg(test)]
mod tests;
