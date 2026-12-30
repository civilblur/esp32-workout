//! The MCP tools (spec "Tools"): six reads and six writes over `training` and `stats`, in one fixed order. Arguments
//! are read into the slice's input types (unknown fields refused); every owner's refusal is a tool result with
//! `isError: true` and `{"error", "detail", "field"?}`, so the assistant can correct itself.

use super::McpState;
use crate::day::Day;
use crate::slices::mcp_access::McpAuth;
use crate::slices::stats::Range;
use crate::slices::training::{
    CommandError, CorrectSet, ExerciseEdit, LogSet, RotationEdit, RoutineEdit, SessionQuery,
    SetHidden,
};
use serde::Deserialize;
use serde::de::DeserializeOwned;
use serde_json::{Value, json};

/// Why `tools/call` gave no ordinary result.
#[derive(Debug)]
pub enum ToolFault {
    /// No tool of that name: JSON-RPC `-32602`.
    UnknownTool,
    /// The arguments or an owner refused: a tool result with `isError: true`.
    Refused {
        code: &'static str,
        detail: String,
        field: Option<String>,
    },
}

fn refused(code: &'static str, detail: impl Into<String>) -> ToolFault {
    ToolFault::Refused {
        code,
        detail: detail.into(),
        field: None,
    }
}

const READ: &str = "read";
const WRITE: &str = "write";

fn id() -> Value {
    json!({"type": "string", "pattern": "^[0-9a-f]{32}$", "description": "32 lower-case hex characters"})
}

fn request_id() -> Value {
    json!({"type": "string", "pattern": "^[A-Za-z0-9_-]{1,64}$",
           "description": "Unique for every new record (for example date, time and exercise); the same again only to retry the same call within 15 minutes"})
}

fn base() -> Value {
    json!({"type": "integer", "minimum": 0,
           "description": "The change_no of the record as you read it; 0 for a new one"})
}

fn day() -> Value {
    json!({"type": "string", "pattern": "^[0-9]{4}-[0-9]{2}-[0-9]{2}$", "description": "YYYY-MM-DD"})
}

fn int(min: i64, max: i64) -> Value {
    json!({"type": "integer", "minimum": min, "maximum": max})
}

fn groups() -> Value {
    json!({"type": "string", "enum": ["chest", "back", "shoulders", "biceps", "triceps", "forearms", "core",
                                       "quads", "hamstrings", "glutes", "calves", "traps"]})
}

fn schema(properties: Value, required: &[&str]) -> Value {
    json!({"type": "object", "properties": properties, "required": required, "additionalProperties": false})
}

fn tool(name: &str, title: &str, description: &str, kind: &str, input: Value) -> Value {
    // Idempotent only where the same arguments always come to the same state: not log_set and the creates, which
    // repeat only with the same request_id within 15 minutes (plan 2 review finding 7).
    let annotations = if kind == READ {
        json!({"readOnlyHint": true})
    } else {
        let idempotent = !matches!(
            name,
            "log_set" | "correct_set" | "save_exercise" | "save_routine"
        );
        json!({"readOnlyHint": false, "destructiveHint": false, "idempotentHint": idempotent})
    };
    json!({"name": name, "title": title, "description": description, "inputSchema": input,
           "annotations": annotations})
}

/// The twelve tools, in the spec's order.
pub fn list() -> Value {
    let item = json!({
        "type": "object",
        "description": "An exercise of the routine ({exercise_id, sets 1-10, reps 1-100, rest_s 0-600}) or the variant block ({variant_block: true}, at most one)",
        "properties": {"exercise_id": id(), "sets": int(1, 10), "reps": int(1, 100), "rest_s": int(0, 600),
                       "variant_block": {"type": "boolean", "const": true}}
    });
    json!([
        tool(
            "list_exercises",
            "List exercises",
            "The exercises (the owner says \"workouts\"), by name, each with its id, change_no and defaults. Weights in grams.",
            READ,
            schema(
                json!({"include_hidden": {"type": "boolean", "default": false}}),
                &[]
            ),
        ),
        tool(
            "list_routines",
            "List routines",
            "The routines with their exercises in order (and the variant block and its variants), and the rotation (the order routines are suggested in).",
            READ,
            schema(
                json!({"include_hidden": {"type": "boolean", "default": false}}),
                &[]
            ),
        ),
        tool(
            "list_sessions",
            "List sessions",
            "Training sessions, newest first, with their day, routine, set count and whether one is running now.",
            READ,
            schema(
                json!({"from_day": day(), "to_day": day(),
                       "limit": {"type": "integer", "minimum": 1, "maximum": 100, "default": 20}}),
                &[],
            ),
        ),
        tool(
            "get_session",
            "Get a session",
            "One session and its sets in the order they were logged (hidden sets too, marked).",
            READ,
            schema(json!({"session_id": id()}), &["session_id"]),
        ),
        tool(
            "get_settings",
            "Get training settings",
            "The training settings: weekly target, reminders, the session gap in minutes, the rest alarm. Read only.",
            READ,
            schema(json!({}), &[]),
        ),
        tool(
            "get_stats",
            "Get stats",
            "Stats as the web app's Stats page shows them: training days per week, sets per muscle group, the exercises' top sets, or one exercise's series.",
            READ,
            schema(
                json!({"view": {"type": "string", "enum": ["training_days", "muscle_groups", "exercises", "exercise"]},
                       "range": {"type": "string", "enum": ["4w", "12w", "6m", "1y", "all"], "default": "12w"},
                       "today": day(),
                       "exercise_id": id()}),
                &["view"],
            ),
        ),
        tool(
            "log_set",
            "Log a set",
            "Logs one set now. It joins the running session of the same routine (none for none); else it starts a session, which needs day (today's date). Returns the ids; repeated is true when this was a retry.",
            WRITE,
            schema(
                json!({"request_id": request_id(), "exercise_id": id(), "weight_g": int(0, 500_000),
                       "reps": int(0, 100), "day": day(), "routine_id": id(),
                       "variant": {"type": "integer", "minimum": 1, "description": "1-based; only with routine_id"}}),
                &["request_id", "exercise_id", "weight_g", "reps"],
            ),
        ),
        tool(
            "correct_set",
            "Correct a set",
            "Corrects a logged set's weight and reps: the old set is hidden and a new one replaces it (a set is never changed in place).",
            WRITE,
            schema(
                json!({"request_id": request_id(), "set_id": id(), "base_change_no": base(),
                       "weight_g": int(0, 500_000), "reps": int(0, 100)}),
                &["request_id", "set_id", "base_change_no", "weight_g", "reps"],
            ),
        ),
        tool(
            "set_hidden",
            "Hide or show a record",
            "Hides (deletes, reversibly) or shows again an exercise, routine, session or set. Nothing is ever removed.",
            WRITE,
            schema(
                json!({"kind": {"type": "string", "enum": ["exercise", "routine", "session", "set"]},
                       "id": id(), "hidden": {"type": "boolean"}, "base_change_no": base()}),
                &["kind", "id", "hidden", "base_change_no"],
            ),
        ),
        tool(
            "save_exercise",
            "Save an exercise",
            "Changes an exercise (id and base_change_no; only the fields given change) or makes a new one (request_id, base_change_no 0, and name, primary, equipment). short, dumbbells and how take null to clear.",
            WRITE,
            schema(
                json!({"id": id(), "request_id": request_id(), "base_change_no": base(),
                       "name": {"type": "string", "description": "1-40 bytes"},
                       "short": {"type": ["string", "null"], "description": "at most 5 characters"},
                       "primary": groups(), "secondary": {"type": "array", "items": groups()},
                       "equipment": {"type": "string", "enum": ["dumbbell", "barbell", "bodyweight", "machine"]},
                       "dumbbells": {"type": ["integer", "null"], "minimum": 1, "maximum": 10},
                       "weight_g": int(0, 500_000), "sets": int(1, 10), "reps": int(1, 100),
                       "rest_s": int(0, 600),
                       "note": {"type": "string", "description": "at most 160 bytes"},
                       "how": {"type": ["string", "null"], "description": "numbered steps, one per line, at most 600 bytes"}}),
                &["base_change_no"],
            ),
        ),
        tool(
            "save_routine",
            "Save a routine",
            "Changes a routine (id and base_change_no; only the fields given change) or makes a new one (request_id, base_change_no 0, and name). items replace the list; an item keeps its other settings when the same exercise stays at its place. Empty variants are dropped.",
            WRITE,
            schema(
                json!({"id": id(), "request_id": request_id(), "base_change_no": base(),
                       "name": {"type": "string", "description": "1-40 bytes"},
                       "short": {"type": ["string", "null"], "description": "at most 5 characters"},
                       "type": {"type": "string", "description": "full_body, push, pull, legs, upper, lower, or another"},
                       "note": {"type": "string"},
                       "items": {"type": "array", "maxItems": 50, "items": item},
                       "variants": {"type": "array", "maxItems": 9,
                                    "items": {"type": "array", "maxItems": 50, "items": {"type": "object"}}}}),
                &["base_change_no"],
            ),
        ),
        tool(
            "save_rotation",
            "Save the rotation",
            "Sets the rotation: the routines in the order they are suggested.",
            WRITE,
            schema(
                json!({"routine_ids": {"type": "array", "maxItems": 20, "items": id()},
                       "base_change_no": base()}),
                &["routine_ids", "base_change_no"],
            ),
        ),
    ])
}

#[derive(Deserialize, Default)]
#[serde(deny_unknown_fields)]
struct ListArgs {
    #[serde(default)]
    include_hidden: bool,
}

#[derive(Deserialize)]
#[serde(deny_unknown_fields)]
struct SessionArgs {
    session_id: String,
}

#[derive(Deserialize, Default)]
#[serde(deny_unknown_fields)]
struct NoArgs {}

#[derive(Deserialize)]
#[serde(deny_unknown_fields)]
struct StatsArgs {
    view: String,
    #[serde(default)]
    range: Option<String>,
    #[serde(default)]
    today: Option<String>,
    #[serde(default)]
    exercise_id: Option<String>,
}

/// The arguments as `T`; absent or `null` is `{}`. A serde error is `bad_arguments` with serde's words.
fn args<T: DeserializeOwned>(v: Value) -> Result<T, ToolFault> {
    let v = if v.is_null() { json!({}) } else { v };
    serde_json::from_value(v).map_err(|e| refused("bad_arguments", e.to_string()))
}

fn command_error(e: CommandError) -> ToolFault {
    let f = e.fault();
    ToolFault::Refused {
        code: f.code,
        detail: f.detail,
        field: f.field,
    }
}

/// A store fault met reading: `internal`, logged, never shown.
fn store_error(e: impl std::fmt::Display) -> ToolFault {
    eprintln!("internal error: {e}");
    refused("internal", "internal error")
}

fn to_value<T: serde::Serialize>(v: T) -> Value {
    serde_json::to_value(v).unwrap_or(Value::Null)
}

/// A tool result: the JSON as `structuredContent` and as one text item.
pub fn result(structured: Value, is_error: bool) -> Value {
    json!({"content": [{"type": "text", "text": structured.to_string()}],
           "structuredContent": structured, "isError": is_error})
}

/// A refusal as the tool result the assistant reads.
pub fn refusal(code: &str, detail: &str, field: Option<&str>) -> Value {
    let mut e = json!({"error": code, "detail": detail});
    if let Some(f) = field {
        e["field"] = json!(f);
    }
    result(e, true)
}

/// Runs a tool for `who`.
pub fn call(state: &McpState, who: &McpAuth, name: &str, a: Value) -> Result<Value, ToolFault> {
    let t = &state.training;
    let structured = match name {
        "list_exercises" => {
            let a: ListArgs = args(a)?;
            json!({"exercises": t.exercises(a.include_hidden).map_err(store_error)?})
        }
        "list_routines" => {
            let a: ListArgs = args(a)?;
            to_value(t.routines(a.include_hidden).map_err(store_error)?)
        }
        "list_sessions" => {
            let q: SessionQuery = args(a)?;
            json!({"sessions": t.sessions(&q).map_err(command_error)?})
        }
        "get_session" => {
            let a: SessionArgs = args(a)?;
            to_value(t.session(&a.session_id).map_err(command_error)?)
        }
        "get_settings" => {
            let _: NoArgs = args(a)?;
            json!({"settings": t.settings().map_err(store_error)?})
        }
        "get_stats" => stats(state, args(a)?)?,
        "log_set" => to_value(t.log_set(who, args::<LogSet>(a)?).map_err(command_error)?),
        "correct_set" => to_value(
            t.correct_set(who, args::<CorrectSet>(a)?)
                .map_err(command_error)?,
        ),
        "set_hidden" => to_value(
            t.set_hidden(who, args::<SetHidden>(a)?)
                .map_err(command_error)?,
        ),
        "save_exercise" => to_value(
            t.save_exercise(who, args::<ExerciseEdit>(a)?)
                .map_err(command_error)?,
        ),
        "save_routine" => to_value(
            t.save_routine(who, args::<RoutineEdit>(a)?)
                .map_err(command_error)?,
        ),
        "save_rotation" => to_value(
            t.save_rotation(who, args::<RotationEdit>(a)?)
                .map_err(command_error)?,
        ),
        _ => return Err(ToolFault::UnknownTool),
    };
    Ok(result(structured, false))
}

/// `get_stats`: the matching `/api/v1/stats/*` reply, with the route's `bad_range`, `bad_today`, `not_found`.
fn stats(state: &McpState, a: StatsArgs) -> Result<Value, ToolFault> {
    let range = match a.range.as_deref() {
        None => Range::W12,
        Some(s) => Range::parse(s)
            .ok_or_else(|| refused("bad_range", "range is 4w, 12w, 6m, 1y or all"))?,
    };
    let today = match a.today.as_deref() {
        None => None,
        Some(s) => Some(Day::parse(s).ok_or_else(|| refused("bad_today", "today is YYYY-MM-DD"))?),
    };
    let s = &state.stats;
    Ok(match a.view.as_str() {
        "training_days" => to_value(s.training_days(range, today).map_err(store_error)?),
        "muscle_groups" => to_value(s.muscle_groups(range, today).map_err(store_error)?),
        "exercises" => to_value(s.exercise_list(range, today).map_err(store_error)?),
        "exercise" => {
            let Some(id) = a.exercise_id else {
                return Err(refused("bad_arguments", "view exercise needs exercise_id"));
            };
            to_value(
                s.exercise_series(&id, range, today)
                    .map_err(store_error)?
                    .ok_or_else(|| refused("not_found", "no such exercise"))?,
            )
        }
        _ => {
            return Err(refused(
                "bad_arguments",
                "view is training_days, muscle_groups, exercises or exercise",
            ));
        }
    })
}
