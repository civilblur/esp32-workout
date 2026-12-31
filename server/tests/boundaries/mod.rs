//! The slice boundary check (spec "Dependency rules"): what the compiler can't see about who may use whom, who may
//! name a table and who may run SQL. Plain string scanning, no regex crate. `slice_boundaries.rs` runs it on the
//! server's sources and on text fixtures, one passing and one failing per rule.
#![allow(dead_code)]

/// One file: `path` relative to `server/` (`src/slices/records/mod.rs`, `migrations/0001_init.sql`).
pub struct SourceFile {
    pub path: String,
    pub text: String,
}

impl SourceFile {
    pub fn new(path: &str, text: &str) -> SourceFile {
        SourceFile {
            path: path.to_string(),
            text: text.to_string(),
        }
    }
}

/// Who may use whom (spec "Dependency rules"): a slice or adapter, and the slices it may name. Arrows point down only.
pub const ALLOWED: &[(&str, &[&str])] = &[
    (
        "api",
        &[
            "db",
            "records",
            "stats",
            "accounts",
            "devices",
            "pictures",
            "home_assistant",
            "sounds",
            "streams",
            "mcp_access",
            "training",
            "restore",
            "live_session",
        ],
    ),
    ("mcp", &["mcp_access", "training", "stats"]),
    // The restore writes only through the owners' `replay` entry points and reads the copies through `db`.
    (
        "restore",
        &[
            "db",
            // To build `accounts` and `devices` on the restored database (their streams close nothing there).
            "streams",
            "records",
            "pictures",
            "accounts",
            "devices",
            "mcp_access",
            "home_assistant",
        ],
    ),
    // `db` beside `records` and `stats`: its entry points take a `Credential` and answer `StoreError` (plan 2 Task 5).
    ("training", &["records", "stats", "db"]),
    // `db` beside `records`: the stats entry points answer `StoreError` (plan 1 Task 8).
    ("stats", &["records", "db"]),
    // A projection: reads `records`' entry points; `db` for `StoreError`.
    ("live_session", &["records", "db"]),
    // `sounds`: a SEND TEST checks the sound's name with `sounds::sound_name`.
    ("home_assistant", &["records", "accounts", "db", "sounds"]),
    ("devices", &["accounts", "streams", "db"]),
    ("accounts", &["streams", "db"]),
    ("mcp_access", &["accounts", "db"]),
    ("records", &["db"]),
    ("pictures", &["db"]),
    ("streams", &["db"]),
    ("sounds", &[]),
    ("db", &[]),
];

/// Every table and the slice that owns it: only that slice's `store.rs` names it in SQL (`db`: any file of
/// `src/slices/db/`).
pub const OWNERS: &[(&str, &str)] = &[
    ("meta", "db"),
    ("change_log_state", "db"),
    ("records", "records"),
    ("accounts", "accounts"),
    ("web_sessions", "accounts"),
    ("devices", "devices"),
    ("pictures", "pictures"),
    ("ha_options", "home_assistant"),
    ("mcp_tokens", "mcp_access"),
];

/// Files that may read every table and write none: the daily backup's digest reads every table (its SQL is built
/// from `sqlite_schema`) to tell whether anything changed since the newest copy (spec rule 3).
/// `db/files.rs` reads a copy's counts (records, sets, pictures, accounts) for the restore's list and summary.
pub const READ_ALL: &[&str] = &["src/slices/db/backup.rs", "src/slices/db/files.rs"];

/// Rule 3's keywords: a table name comes after one of them.
const TABLE_KEYWORDS: &[&str] = &["FROM", "INTO", "UPDATE", "JOIN", "TABLE", "EXISTS"];
/// Rule 4's keywords: a literal that starts with one of them is SQL.
const SQL_KEYWORDS: &[&str] = &[
    "SELECT",
    "INSERT",
    "UPDATE",
    "DELETE",
    "REPLACE",
    "WITH",
    "CREATE",
    "DROP",
    "ALTER",
    "PRAGMA",
    "VACUUM",
    "BEGIN",
    "COMMIT",
    "ROLLBACK",
    "SAVEPOINT",
    "RELEASE",
];

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum Role<'a> {
    /// A file of `src/slices/<slice>/`.
    Slice(&'a str),
    /// `src/slices/mod.rs`: builds every slice.
    SlicesRoot,
    /// `api` (`src/api/`, `src/main.rs`, `src/config.rs`) or `mcp` (`src/mcp/`).
    Adapter(&'a str),
    Kernel,
    Migration,
}

fn role(path: &str) -> Role<'_> {
    if path.starts_with("migrations/") {
        return Role::Migration;
    }
    if let Some(rest) = path.strip_prefix("src/slices/") {
        return match rest.split_once('/') {
            Some((slice, _)) => Role::Slice(slice),
            None => match rest.strip_suffix(".rs") {
                Some("mod") => Role::SlicesRoot,
                Some(slice) => Role::Slice(slice),
                None => Role::SlicesRoot,
            },
        };
    }
    if path.starts_with("src/api/") || path == "src/main.rs" || path == "src/config.rs" {
        return Role::Adapter("api");
    }
    if path.starts_with("src/mcp/") {
        return Role::Adapter("mcp");
    }
    Role::Kernel
}

fn is_ident(c: char) -> bool {
    c.is_alphanumeric() || c == '_'
}

fn slice_names() -> impl Iterator<Item = &'static str> {
    ALLOWED
        .iter()
        .map(|(n, _)| *n)
        .filter(|n| *n != "api" && *n != "mcp")
}

fn is_slice_name(name: &str) -> bool {
    slice_names().any(|n| n == name)
}

fn allowed(from: &str, to: &str) -> bool {
    from == to
        || ALLOWED
            .iter()
            .any(|(a, list)| *a == from && list.contains(&to))
}

/// The byte offsets where `word` starts in `text` with no identifier character just before it (and, when `word`
/// ends in an identifier character, none just after it).
fn find_word(text: &str, word: &str) -> Vec<usize> {
    let mut out = Vec::new();
    let mut from = 0;
    while let Some(i) = text[from..].find(word) {
        let at = from + i;
        let before = text[..at].chars().next_back();
        let after = text[at + word.len()..].chars().next();
        let ends_ident = word.chars().next_back().is_some_and(is_ident);
        if !before.is_some_and(is_ident) && !(ends_ident && after.is_some_and(is_ident)) {
            out.push(at);
        }
        from = at + word.len();
    }
    out
}

/// The identifier at the start of `text`, if any.
fn ident_at(text: &str) -> &str {
    let end = text
        .char_indices()
        .find(|(_, c)| !is_ident(*c))
        .map_or(text.len(), |(i, _)| i);
    &text[..end]
}

enum Piece {
    Code(String),
    /// A string literal: its full source text and its content (escapes kept as written).
    Str {
        source: String,
        content: String,
    },
}

/// Splits Rust source into code and string literals, dropping comments (line, block, nested, doc).
fn pieces(text: &str) -> Vec<Piece> {
    let c: Vec<char> = text.chars().collect();
    let mut out = Vec::new();
    let mut code = String::new();
    let mut i = 0;
    let n = c.len();
    while i < n {
        // Comments.
        if c[i] == '/' && i + 1 < n && c[i + 1] == '/' {
            while i < n && c[i] != '\n' {
                i += 1;
            }
            code.push(' ');
            continue;
        }
        if c[i] == '/' && i + 1 < n && c[i + 1] == '*' {
            let mut depth = 0;
            while i < n {
                if c[i] == '/' && i + 1 < n && c[i + 1] == '*' {
                    depth += 1;
                    i += 2;
                } else if c[i] == '*' && i + 1 < n && c[i + 1] == '/' {
                    depth -= 1;
                    i += 2;
                    if depth == 0 {
                        break;
                    }
                } else {
                    i += 1;
                }
            }
            code.push(' ');
            continue;
        }
        // Raw strings: r"…", r#"…"#, br"…" (not part of an identifier).
        let prev_ident = i > 0 && is_ident(c[i - 1]);
        if !prev_ident && (c[i] == 'r' || (c[i] == 'b' && i + 1 < n && c[i + 1] == 'r')) {
            let mut j = if c[i] == 'b' { i + 2 } else { i + 1 };
            let mut hashes = 0;
            while j < n && c[j] == '#' {
                hashes += 1;
                j += 1;
            }
            if j < n && c[j] == '"' {
                let start = i;
                j += 1;
                let content_start = j;
                loop {
                    if j >= n {
                        break;
                    }
                    if c[j] == '"' && (0..hashes).all(|k| j + 1 + k < n && c[j + 1 + k] == '#') {
                        break;
                    }
                    j += 1;
                }
                let content: String = c[content_start..j.min(n)].iter().collect();
                let end = (j + 1 + hashes).min(n);
                let source: String = c[start..end].iter().collect();
                out.push(Piece::Code(std::mem::take(&mut code)));
                out.push(Piece::Str { source, content });
                i = end;
                continue;
            }
        }
        // Normal and byte strings.
        if c[i] == '"' || (!prev_ident && c[i] == 'b' && i + 1 < n && c[i + 1] == '"') {
            let start = i;
            let mut j = if c[i] == 'b' { i + 2 } else { i + 1 };
            let content_start = j;
            while j < n && c[j] != '"' {
                if c[j] == '\\' {
                    j += 1;
                }
                j += 1;
            }
            let content: String = c[content_start..j.min(n)].iter().collect();
            let end = (j + 1).min(n);
            let source: String = c[start..end].iter().collect();
            out.push(Piece::Code(std::mem::take(&mut code)));
            out.push(Piece::Str { source, content });
            i = end;
            continue;
        }
        // Char literals ('x', '\n', '\''), not lifetimes ('a).
        if c[i] == '\'' {
            if i + 1 < n && c[i + 1] == '\\' {
                let mut j = i + 2;
                while j < n && c[j] != '\'' {
                    j += 1;
                }
                code.push_str("' '");
                i = j + 1;
                continue;
            }
            if i + 2 < n && c[i + 2] == '\'' {
                code.push_str("' '");
                i += 3;
                continue;
            }
        }
        code.push(c[i]);
        i += 1;
    }
    out.push(Piece::Code(code));
    out
}

/// `text` without its comments (line, block, doc); string literals stay as written.
pub fn strip_comments(text: &str) -> String {
    pieces(text)
        .into_iter()
        .map(|p| match p {
            Piece::Code(s) => s,
            Piece::Str { source, .. } => source,
        })
        .collect()
}

/// `text` without comments and with every string literal emptied: only code is left.
fn code_only(text: &str) -> String {
    pieces(text)
        .into_iter()
        .map(|p| match p {
            Piece::Code(s) => s,
            Piece::Str { .. } => "\"\"".to_string(),
        })
        .collect()
}

/// The contents of every string literal of `text` (normal and raw, escapes kept as written), each with its
/// whitespace runs made one space.
pub fn string_literals(text: &str) -> Vec<String> {
    pieces(text)
        .into_iter()
        .filter_map(|p| match p {
            Piece::Str { content, .. } => {
                Some(content.split_whitespace().collect::<Vec<_>>().join(" "))
            }
            Piece::Code(_) => None,
        })
        .collect()
}

/// Every violation in `files` (Rust sources) and `migrations` (`.sql`), one message each, naming the file and the
/// rule. Empty when the server keeps its boundaries.
pub fn check(files: &[SourceFile], migrations: &[SourceFile]) -> Vec<String> {
    let mut out = Vec::new();
    let test_only = test_only_files(files);
    for f in files {
        check_file(f, test_only.contains(&f.path), &mut out);
    }
    for m in migrations {
        rule7(m, &mut out);
    }
    out
}

/// The files declared `#[cfg(test)] mod <name>;` by their parent (`<dir>/<name>.rs` beside a `mod.rs`, or
/// `<file stem>/<name>.rs`): test code only, which rules 11 and 12 skip. A file is skipped only when so declared, never
/// by its name alone.
pub fn test_only_files(files: &[SourceFile]) -> std::collections::HashSet<String> {
    let mut out = std::collections::HashSet::new();
    for f in files {
        let code = code_only(&f.text);
        let mut from = 0;
        while let Some(i) = code[from..].find("#[cfg(test)]") {
            let at = from + i + "#[cfg(test)]".len();
            from = at;
            let mut rest = code[at..].trim_start();
            if let Some(r) = rest.strip_prefix("pub") {
                rest = r.trim_start();
                if rest.starts_with('(') {
                    let Some(close) = rest.find(')') else {
                        continue;
                    };
                    rest = rest[close + 1..].trim_start();
                }
            }
            let Some(r) = rest.strip_prefix("mod ") else {
                continue;
            };
            let name = ident_at(r.trim_start());
            if name.is_empty() || !r.trim_start()[name.len()..].trim_start().starts_with(';') {
                continue;
            }
            let dir = match f
                .path
                .strip_suffix("/mod.rs")
                .or_else(|| f.path.strip_suffix("/lib.rs"))
            {
                Some(d) => d.to_string(),
                None => f.path.trim_end_matches(".rs").to_string(),
            };
            out.insert(format!("{dir}/{name}.rs"));
        }
    }
    out
}

fn check_file(f: &SourceFile, test_only: bool, out: &mut Vec<String>) {
    let path = f.path.as_str();
    let role = role(path);
    let code = code_only(&f.text);
    let paths = crate_paths(path, &code);
    rule1(path, role, &paths, out);
    rule2(path, role, &paths, out);
    let literals = string_literals(&f.text);
    rule3(path, &literals, out);
    rule4(path, &code, &literals, out);
    rule8(path, role, &paths, out);
    rule5(path, &code, out);
    rule6(path, role, &code, out);
    rule9(path, &code, &literals, out);
    rule10(path, &f.text, out);
    if !test_only {
        rule11(path, &code, out);
        rule12(path, &code, out);
        rule13(path, &code, out);
    }
}

/// `code` with the relative paths that reach a crate-root module from outside `src/slices/` written as
/// `crate::…` (`super::slices::` and `super::super::slices::` in `src/mcp/`, `super::api` in the kernel, …), so rules
/// 1, 2 and 8 see them. Inside `src/slices/`, `super::super` is refused by rule 2 and `super::<slice>` read by rule 1.
fn crate_paths(path: &str, code: &str) -> String {
    if path.starts_with("src/slices/") {
        return code.to_string();
    }
    let mut out = code.to_string();
    for module in ["slices", "api", "mcp", "config"] {
        for prefix in ["super::super::", "super::"] {
            let from = format!("{prefix}{module}");
            let mut done = String::with_capacity(out.len());
            let mut rest = out.as_str();
            while let Some(i) = rest.find(&from) {
                let before = rest[..i].chars().next_back();
                let after = rest[i + from.len()..].chars().next();
                done.push_str(&rest[..i]);
                if before.is_some_and(is_ident) || after.is_some_and(is_ident) {
                    done.push_str(&from);
                } else {
                    done.push_str("crate::");
                    done.push_str(module);
                }
                rest = &rest[i + from.len()..];
            }
            done.push_str(rest);
            out = done;
        }
    }
    out
}

/// The slice or adapter whose edges rule 1 checks, if `role` has any.
fn user_of(role: Role<'_>) -> Option<&str> {
    match role {
        Role::Slice(s) => Some(s),
        Role::Adapter(a) => Some(a),
        Role::SlicesRoot => Some("api"),
        Role::Kernel | Role::Migration => None,
    }
}

/// Rule 1: `crate::slices::<b>` (and, in a slice's `mod.rs`, `super::<b>`) only along the graph.
fn rule1(path: &str, role: Role<'_>, code: &str, out: &mut Vec<String>) {
    let Some(from) = user_of(role) else { return };
    let mut used = Vec::new();
    for at in find_word(code, "crate::slices::") {
        let b = ident_at(&code[at + "crate::slices::".len()..]);
        if !b.is_empty() {
            used.push(b.to_string());
        }
    }
    if let Role::Slice(s) = role
        && path == format!("src/slices/{s}/mod.rs")
    {
        for at in find_word(code, "super::") {
            let b = ident_at(&code[at + "super::".len()..]);
            if is_slice_name(b) {
                used.push(b.to_string());
            }
        }
    }
    let label = if role == Role::SlicesRoot {
        "slices"
    } else {
        from
    };
    for b in used {
        // An item of `src/slices/mod.rs` (`Slices`, `HaConfig`): the adapters build the slices with it; a slice
        // naming it would reach every other slice.
        if b.starts_with(char::is_uppercase) {
            if matches!(role, Role::Slice(_)) {
                out.push(format!(
                    "{path}: {label} may not use the slices root's {b} (rule 1)"
                ));
            }
            continue;
        }
        if !allowed(from, &b) {
            let msg = format!("{path}: {label} may not use {b} (rule 1)");
            if !out.contains(&msg) {
                out.push(msg);
            }
        }
    }
}

/// Rule 2: no grouped, glob, aliased or bare slice import, no re-export of another slice from a slice, no
/// `super::super` inside `slices/`.
fn rule2(path: &str, role: Role<'_>, code: &str, out: &mut Vec<String>) {
    let mut fail = |what: &str| out.push(format!("{path}: {what} (rule 2)"));
    for at in find_word(code, "crate::slices") {
        let rest = code[at + "crate::slices".len()..].trim_start();
        if let Some(after) = rest.strip_prefix("::") {
            let after = after.trim_start();
            if after.starts_with('{') || after.starts_with('*') {
                fail("a grouped slice import crate::slices::{…}");
                continue;
            }
            let b = ident_at(after);
            let tail = after[b.len()..].trim_start();
            if tail.starts_with("as") && !tail[2..].starts_with(is_ident) {
                fail(&format!("an alias of crate::slices::{b}"));
            }
        } else if rest.starts_with("as") && !rest[2..].starts_with(is_ident) {
            fail("an alias of crate::slices");
        } else if rest.starts_with(';') || rest.starts_with(',') || rest.starts_with('}') {
            fail("a bare crate::slices import");
        }
    }
    // `use crate as c;` (then `c::slices::…`) and `extern crate self as c;`.
    for at in find_word(code, "crate") {
        let rest = code[at + "crate".len()..].trim_start();
        let rest = rest.strip_prefix("self").map_or(rest, str::trim_start);
        if rest.starts_with("as") && !rest[2..].starts_with(is_ident) {
            fail("an alias of crate");
        }
    }
    // `use crate::{slices, …}`, `use crate::{…, slices::x}` and `use crate::{self as c}`.
    for at in find_word(code, "crate::{") {
        let inner = &code[at + "crate::{".len()..];
        let inner = &inner[..inner.find('}').unwrap_or(inner.len())];
        if !find_word(inner, "slices").is_empty() {
            fail("a grouped slice import crate::{slices…}");
        }
        for s in find_word(inner, "self") {
            let rest = inner[s + "self".len()..].trim_start();
            if rest.starts_with("as") && !rest[2..].starts_with(is_ident) {
                fail("an alias of crate");
            }
        }
    }
    if matches!(role, Role::Slice(_) | Role::SlicesRoot) {
        for at in find_word(code, "use") {
            let rest = code[at + 3..].trim_start();
            if !rest.starts_with("crate::slices::") {
                continue;
            }
            let before = code[..at].trim_end();
            let public = before.ends_with("pub")
                || (before.ends_with(')')
                    && before.rfind("pub").is_some_and(|p| {
                        !before[p..].contains(';') && before[p + 3..].trim_start().starts_with('(')
                    }));
            if public {
                fail("a pub use of crate::slices:: re-exports another slice");
            }
        }
        if !find_word(code, "super::super").is_empty() {
            fail("super::super inside slices/");
        }
    }
}

fn owner_of(table: &str) -> Option<&'static str> {
    OWNERS.iter().find(|(t, _)| *t == table).map(|(_, o)| *o)
}

fn owner_place(owner: &str) -> String {
    if owner == "db" {
        "src/slices/db/".to_string()
    } else {
        format!("src/slices/{owner}/store.rs")
    }
}

fn is_owner_file(path: &str, owner: &str) -> bool {
    if owner == "db" {
        path.starts_with("src/slices/db/")
    } else {
        path == owner_place(owner)
    }
}

/// The places in `lit` where an upper-case `keyword` stands as a word followed by whitespace or the literal's end.
fn keyword_ends(lit: &str, keyword: &str) -> Vec<usize> {
    find_word(lit, keyword)
        .into_iter()
        .map(|at| at + keyword.len())
        .filter(|&end| lit[end..].is_empty() || lit[end..].starts_with(char::is_whitespace))
        .collect()
}

/// The table name at the start of `text` (after a keyword): one leading quote (`"`, `\"` as a Rust literal holds
/// it, `` ` ``, `[`) and a `main.` or `temp.` schema are skipped, so `FROM "devices"` and `FROM main.devices` count.
fn table_at(text: &str) -> String {
    let unquote = |t: &str| -> String {
        let t = t.trim_start();
        let t = t
            .strip_prefix("\\\"")
            .or_else(|| t.strip_prefix(['"', '`', '[']))
            .unwrap_or(t);
        t.to_string()
    };
    let mut t = unquote(text);
    let name = ident_at(&t).to_ascii_lowercase();
    if (name == "main" || name == "temp") && t[name.len()..].starts_with('.') {
        t = unquote(&t[name.len() + 1..]);
    }
    ident_at(&t).to_ascii_lowercase()
}

/// Rule 3: a table name after `FROM`, `INTO`, `UPDATE`, `JOIN`, `TABLE`, `EXISTS` only in its owner's store (the
/// backup may read every table).
fn rule3(path: &str, literals: &[String], out: &mut Vec<String>) {
    for lit in literals {
        // SQLite reads keywords and table names in any case. ASCII upper case keeps the byte offsets. A keyword
        // written in lower or mixed case counts only in a literal that is SQL (rule 4), so "sets come from records"
        // stays prose.
        let upper = lit.to_ascii_uppercase();
        let reads_only = upper.trim_start().starts_with("SELECT ");
        let sql = is_sql(lit.trim_start());
        for kw in TABLE_KEYWORDS {
            for end in keyword_ends(&upper, kw) {
                if !sql && &lit[end - kw.len()..end] != *kw {
                    continue;
                }
                let table = table_at(&lit[end..]);
                let Some(owner) = owner_of(&table) else {
                    continue;
                };
                if is_owner_file(path, owner) {
                    continue;
                }
                let read = matches!(*kw, "FROM" | "JOIN" | "EXISTS") && reads_only;
                if READ_ALL.contains(&path) && read {
                    continue;
                }
                let msg = format!(
                    "{path}: names table {table} outside {} (rule 3)",
                    owner_place(owner)
                );
                if !out.contains(&msg) {
                    out.push(msg);
                }
            }
        }
    }
}

fn may_run_sql(path: &str) -> bool {
    if path.starts_with("src/slices/db/") {
        return true;
    }
    match path.strip_prefix("src/slices/") {
        Some(rest) => rest
            .split_once('/')
            .is_some_and(|(_, file)| file == "store.rs"),
        None => false,
    }
}

/// A literal that is SQL: an upper-case statement keyword followed by whitespace or the end, or a statement's shape
/// in any case (`select … from`, `insert into`, `update x set y =`, `delete from`, `create table`, a bare `begin`,
/// …). Prose that starts with such a word ("Update the list", "update a set by hiding it", "End of the list",
/// "updated_at_ms", "create_entry") is not: in lower or mixed case a keyword counts only with SQL around it.
fn is_sql(lit: &str) -> bool {
    let first = ident_at(lit);
    let rest = &lit[first.len()..];
    let ends_word = rest.is_empty() || rest.starts_with(char::is_whitespace);
    if !ends_word {
        return false;
    }
    if SQL_KEYWORDS.contains(&first) {
        return true;
    }
    let upper = lit.to_ascii_uppercase();
    let upper = upper.trim_end().trim_end_matches(';').trim_end();
    let raw: Vec<&str> = upper.split_whitespace().collect();
    let words: Vec<&str> = raw
        .iter()
        .map(|w| w.trim_matches(|c: char| !is_ident(c)))
        .collect();
    let word = |i: usize| words.get(i).copied().unwrap_or("");
    let is_name = |w: &str| !w.is_empty() && w.chars().all(is_ident);
    // `begin` or `end` alone is prose ("End", "begin") unless it is written in upper case (plan 2 review 10); a lone
    // `commit`, `rollback` or `vacuum` stays SQL in any case (plan 1's fixtures: no prose says them alone).
    let one_word = raw.len() == 1 && first.chars().all(|c| !c.is_ascii_lowercase());
    let alone_word = raw.len() == 1;
    // The end of a statement after `at` words: nothing more, or a clause.
    let clause_at = |i: usize| {
        raw.len() == i
            || matches!(word(i), "WHERE" | "RETURNING" | "ORDER" | "LIMIT")
            || raw[i - 1].ends_with(';')
    };
    // The words after the first, exactly one of `forms` (each a list of optional-free word patterns; "_" is a name).
    let alone = |forms: &[&[&str]]| {
        forms.iter().any(|f| {
            f.len() == raw.len() - 1
                && f.iter()
                    .zip(&raw[1..])
                    .all(|(p, w)| if *p == "_" { is_name(w) } else { p == w })
        })
    };
    match word(0) {
        "SELECT" => match words[1..].iter().position(|w| *w == "FROM") {
            // The list before FROM: one item, or one with `*`, `,` or `(` (prose has several bare words).
            Some(at) => {
                let list = &raw[1..1 + at];
                list.len() == 1 || list.iter().any(|w| w.contains(['*', ',', '(']))
            }
            None => false,
        },
        "INSERT" => matches!(word(1), "INTO" | "OR"),
        "REPLACE" => word(1) == "INTO",
        // `update [or <x>] <name> set <column> = …`.
        "UPDATE" => {
            (word(2) == "SET" || (word(1) == "OR" && word(4) == "SET")) && upper.contains('=')
        }
        // `delete from <name>` and the end, `;` or a clause ("delete from the list" is prose).
        "DELETE" => {
            word(1) == "FROM"
                && is_name(raw.get(2).map_or("", |w| w.trim_end_matches(';')))
                && clause_at(3)
        }
        // `create [unique|temp] index|table|… <name>` with its `on`, `(` or `as` ("Create index card" is prose).
        "CREATE" => {
            let at = 1 + usize::from(matches!(word(1), "UNIQUE" | "TEMP" | "TEMPORARY"));
            matches!(word(at), "TABLE" | "INDEX" | "TRIGGER" | "VIEW")
                && (upper.contains('(')
                    || raw.len() > at + 2 && matches!(word(at + 2), "ON" | "AS" | "IF"))
        }
        "DROP" | "ALTER" => matches!(word(1), "TABLE" | "INDEX" | "TRIGGER" | "VIEW"),
        // `with <name> as (…)` and then a statement that is SQL on its own ("… select one" is prose).
        "WITH" => {
            (upper.contains(" AS (") || upper.contains(" AS("))
                && ["SELECT", "INSERT", "UPDATE", "DELETE"]
                    .iter()
                    .filter_map(|k| upper.rfind(&format!(") {k} ")))
                    .max()
                    .is_some_and(|at| is_sql(&lit[at + 2..]))
        }
        "BEGIN" => {
            one_word
                || alone(&[
                    &["TRANSACTION"],
                    &["DEFERRED"],
                    &["IMMEDIATE"],
                    &["EXCLUSIVE"],
                    &["DEFERRED", "TRANSACTION"],
                    &["IMMEDIATE", "TRANSACTION"],
                    &["EXCLUSIVE", "TRANSACTION"],
                ])
        }
        "COMMIT" => alone_word || alone(&[&["TRANSACTION"]]),
        "END" => one_word || alone(&[&["TRANSACTION"]]),
        "ROLLBACK" => {
            alone_word
                || alone(&[
                    &["TRANSACTION"],
                    &["TO", "_"],
                    &["TO", "SAVEPOINT", "_"],
                    &["TRANSACTION", "TO", "_"],
                    &["TRANSACTION", "TO", "SAVEPOINT", "_"],
                ])
        }
        "SAVEPOINT" => alone(&[&["_"]]),
        "RELEASE" => alone(&[&["_"], &["SAVEPOINT", "_"]]),
        // `PRAGMA <name>` followed by the end, `=` or `(`.
        "PRAGMA" => {
            let after = upper["PRAGMA".len()..].trim_start();
            let name = ident_at(after);
            let tail = after[name.len()..].trim_start();
            !name.is_empty() && (tail.is_empty() || tail.starts_with(['=', '(']))
        }
        "VACUUM" => alone_word || word(1) == "INTO",
        _ => false,
    }
}

/// Rule 4: SQL and `rusqlite` only in `slices/db/**` and the slices' `store.rs`.
fn rule4(path: &str, code: &str, literals: &[String], out: &mut Vec<String>) {
    if may_run_sql(path) {
        return;
    }
    for lit in literals {
        let lit = lit.trim_start();
        if is_sql(lit) {
            out.push(format!("{path}: SQL \"{lit}\" outside a store (rule 4)"));
        }
    }
    if !find_word(code, "rusqlite").is_empty() {
        out.push(format!("{path}: names rusqlite outside a store (rule 4)"));
    }
}

/// Rule 5: a slice's `store` and `model` stay private.
fn rule5(path: &str, code: &str, out: &mut Vec<String>) {
    let Role::Slice(s) = role(path) else { return };
    if path != format!("src/slices/{s}/mod.rs") {
        return;
    }
    for at in find_word(code, "mod") {
        let name = ident_at(code[at + 3..].trim_start());
        if name != "store" && name != "model" {
            continue;
        }
        let before = code[..at].trim_end();
        if before.ends_with("pub")
            || (before.ends_with(')')
                && before
                    .rfind("pub")
                    .is_some_and(|p| !before[p..].contains(';')))
        {
            out.push(format!("{path}: pub mod {name} in a slice (rule 5)"));
        }
    }
    // `pub use store::create;` would hand out the slice's writes; a type (`pub use store::DeviceRow;`) is fine.
    for at in find_word(code, "use") {
        if !is_public(&code[..at]) {
            continue;
        }
        let rest = code[at + 3..].trim_start();
        let rest = rest.strip_prefix("self::").unwrap_or(rest);
        let Some(after) = rest.strip_prefix("store::") else {
            continue;
        };
        let after = after.trim_start();
        let items: Vec<&str> = match after.strip_prefix('{') {
            Some(inner) => inner[..inner.find('}').unwrap_or(inner.len())]
                .split(',')
                .map(str::trim)
                .filter(|x| !x.is_empty())
                .collect(),
            None => vec![after],
        };
        for item in items {
            let name = ident_at(item);
            if name.is_empty() || !name.starts_with(char::is_uppercase) {
                out.push(format!(
                    "{path}: pub use store::{} re-exports a store function (rule 5)",
                    if name.is_empty() { "*" } else { name }
                ));
            }
        }
    }
}

/// The text before a `use` or `mod` ends with `pub` or `pub(…)`.
fn is_public(before: &str) -> bool {
    let before = before.trim_end();
    before.ends_with("pub")
        || (before.ends_with(')')
            && before.rfind("pub").is_some_and(|p| {
                !before[p..].contains(';') && before[p + 3..].trim_start().starts_with('(')
            }))
}

/// Rule 6: `seams` only inside the slice that defines it (they are for the integration tests).
fn rule6(path: &str, role: Role<'_>, code: &str, out: &mut Vec<String>) {
    for at in find_word(code, "seams") {
        let ok = match role {
            Role::Slice(s) => {
                // `crate::slices::<b>::seams` with b another slice fails; the slice's own `seams` passes.
                let before = &code[..at];
                match before.strip_suffix("::") {
                    Some(prefix) => {
                        let owner: String = prefix
                            .chars()
                            .rev()
                            .take_while(|c| is_ident(*c))
                            .collect::<Vec<_>>()
                            .into_iter()
                            .rev()
                            .collect();
                        let from_slices =
                            prefix[..prefix.len() - owner.len()].ends_with("crate::slices::");
                        !from_slices || owner == s
                    }
                    None => true,
                }
            }
            _ => false,
        };
        if !ok {
            out.push(format!("{path}: names seams outside its slice (rule 6)"));
            return;
        }
    }
}

/// Rule 7: every table a migration makes has an owner.
fn rule7(m: &SourceFile, out: &mut Vec<String>) {
    for end in keyword_ends(&m.text, "TABLE") {
        let before = m.text[..end - "TABLE".len()].trim_end();
        if !before.ends_with("CREATE") {
            continue;
        }
        let mut rest = m.text[end..].trim_start();
        if let Some(r) = rest.strip_prefix("IF NOT EXISTS") {
            rest = r.trim_start();
        }
        let table = ident_at(rest);
        if owner_of(table).is_none() {
            out.push(format!(
                "{}: table {table} has no owner in OWNERS (rule 7)",
                m.path
            ));
        }
    }
}

/// Rule 8: slices and the MCP adapter don't name the HTTP adapter, `config` or `AppState`; the kernel names no slice
/// and no adapter (`src/lib.rs`, which declares the modules, aside).
fn rule8(path: &str, role: Role<'_>, code: &str, out: &mut Vec<String>) {
    let banned: &[&str] = match role {
        Role::Slice(_) | Role::SlicesRoot => {
            &["crate::api", "crate::mcp", "crate::config", "AppState"]
        }
        Role::Adapter("mcp") => &["crate::api", "crate::config", "AppState"],
        Role::Kernel if path != "src/lib.rs" => {
            &["crate::slices", "crate::api", "crate::mcp", "crate::config"]
        }
        _ => &[],
    };
    for word in banned {
        if !find_word(code, word).is_empty() {
            out.push(format!("{path}: names {word} (rule 8)"));
        }
    }
}

/// Rule 9: transactions, `query_only` and the authorizer only in `src/slices/db/` (the change log's helpers own them).
fn rule9(path: &str, code: &str, literals: &[String], out: &mut Vec<String>) {
    if path.starts_with("src/slices/db/") {
        return;
    }
    for pat in [
        ".transaction(",
        ".unchecked_transaction(",
        ".savepoint(",
        "Transaction::new",
        ".commit()",
        ".authorizer(",
    ] {
        if code.contains(pat) {
            out.push(format!("{path}: {pat} outside src/slices/db/ (rule 9)"));
        }
    }
    let in_literal = literals
        .iter()
        .any(|l| l.to_ascii_lowercase().contains("query_only"));
    if !find_word(code, "query_only").is_empty() || in_literal {
        out.push(format!(
            "{path}: query_only outside src/slices/db/ (rule 9)"
        ));
    }
}

/// A literal that writes: rule 4's `INSERT`, `UPDATE`, `DELETE`, `REPLACE`.
fn is_write(lit: &str) -> bool {
    let lit = lit.trim_start();
    is_sql(lit)
        && ["INSERT", "UPDATE", "DELETE", "REPLACE"]
            .contains(&ident_at(lit).to_ascii_uppercase().as_str())
}

/// The index of the bracket that closes the one at `open` (`(`/`)` or `{`/`}`), in `c`.
fn closing(c: &[char], open: usize) -> Option<usize> {
    let (o, e) = (c[open], if c[open] == '(' { ')' } else { '}' });
    let mut depth = 0;
    for (i, &ch) in c.iter().enumerate().skip(open) {
        if ch == o {
            depth += 1;
        } else if ch == e {
            depth -= 1;
            if depth == 0 {
                return Some(i);
            }
        }
    }
    None
}

/// Rule 10: in a slice's `store.rs`, a function whose body holds a write statement, or names a `const`/`static` that
/// holds one, takes `&WriteTx` or `&Bookkeeping`.
fn rule10(path: &str, text: &str, out: &mut Vec<String>) {
    let is_store = path
        .strip_prefix("src/slices/")
        .and_then(|r| r.split_once('/'))
        .is_some_and(|(_, file)| file == "store.rs");
    if !is_store {
        return;
    }
    // The code with each literal as a marker `\u{1}<index>\u{1}`, so brackets in literals don't count.
    let mut marked = String::new();
    let mut writes = Vec::new();
    for p in pieces(text) {
        match p {
            Piece::Code(c) => marked.push_str(&c),
            Piece::Str { content, .. } => {
                marked.push_str(&format!("\u{1}{}\u{1}", writes.len()));
                writes.push(is_write(
                    &content.split_whitespace().collect::<Vec<_>>().join(" "),
                ));
            }
        }
    }
    let holds_write = |code: &str| {
        code.split('\u{1}')
            .skip(1)
            .step_by(2)
            .any(|n| n.parse::<usize>().is_ok_and(|i| writes[i]))
    };
    // `const` and `static` items whose value holds a write.
    let mut names = Vec::new();
    for kw in ["const", "static"] {
        for at in find_word(&marked, kw) {
            let rest = marked[at + kw.len()..].trim_start();
            let rest = rest.strip_prefix("mut ").unwrap_or(rest).trim_start();
            let name = ident_at(rest);
            if name.is_empty() || name == "fn" {
                continue;
            }
            let value = rest.split(';').next().unwrap_or("");
            if holds_write(value) {
                names.push(name.to_string());
            }
        }
    }
    let c: Vec<char> = marked.chars().collect();
    let byte_to_char = |b: usize| marked[..b].chars().count();
    for at in find_word(&marked, "fn") {
        let start = byte_to_char(at);
        let Some(open) = (start..c.len()).find(|&i| c[i] == '(') else {
            continue;
        };
        let name: String = c[start + 2..open]
            .iter()
            .collect::<String>()
            .trim()
            .to_string();
        let Some(close) = closing(&c, open) else {
            continue;
        };
        let params: String = c[open..=close].iter().collect();
        let Some(body_open) = (close..c.len()).find(|&i| c[i] == '{' || c[i] == ';') else {
            continue;
        };
        if c[body_open] == ';' {
            continue;
        }
        let Some(body_close) = closing(&c, body_open) else {
            continue;
        };
        let body: String = c[body_open..=body_close].iter().collect();
        let writes_here =
            holds_write(&body) || names.iter().any(|n| !find_word(&body, n).is_empty());
        if writes_here && !params.contains("WriteTx") && !params.contains("Bookkeeping") {
            out.push(format!(
                "{path}: fn {name} writes without &WriteTx or &Bookkeeping (rule 10)"
            ));
        }
    }
}

/// The files that may write files (spec "Enforcement", rule 11).
const FILE_WRITERS: &[&str] = &[
    "src/slices/db/backup.rs",
    "src/slices/db/change_log.rs",
    "src/slices/db/files.rs",
    "src/slices/db/lock.rs",
    "src/slices/home_assistant/session_file.rs",
];

/// Rule 11: file writes only in `FILE_WRITERS`, matched after `use … as` aliases of `std::fs`, `std::fs::File`,
/// `std::fs::OpenOptions` and `tokio::fs` are resolved.
fn rule11(path: &str, code: &str, out: &mut Vec<String>) {
    if FILE_WRITERS.contains(&path) {
        return;
    }
    let mut code = without_test_modules(code);
    for target in [
        "std::fs::OpenOptions",
        "std::fs::File",
        "std::fs",
        "tokio::fs",
    ] {
        let mut from = 0;
        while let Some(i) = code[from..].find(&format!("use {target} as ")) {
            let at = from + i + format!("use {target} as ").len();
            let alias = ident_at(&code[at..]).to_string();
            from = at;
            if alias.is_empty() {
                continue;
            }
            let mut resolved = String::new();
            let mut last = 0;
            for w in find_word(&code, &alias) {
                // Not the alias's own `use` line.
                if w == at {
                    continue;
                }
                resolved.push_str(&code[last..w]);
                resolved.push_str(target);
                last = w + alias.len();
            }
            resolved.push_str(&code[last..]);
            code = resolved;
        }
    }
    let mut hits: Vec<&str> = [
        "File::create",
        "File::create_new",
        "File::options",
        "OpenOptions",
        "fs::write",
        "fs::rename",
        "fs::remove_file",
        "fs::remove_dir",
        "fs::remove_dir_all",
        "fs::copy",
        "create_dir",
        "create_dir_all",
        "DirBuilder",
        "set_permissions",
        "fs::hard_link",
        "symlink",
    ]
    .into_iter()
    .filter(|w| !find_word(&code, w).is_empty())
    .collect();
    for w in [
        "write",
        "rename",
        "remove_file",
        "remove_dir",
        "remove_dir_all",
        "copy",
        "create_dir",
        "create_dir_all",
        "File",
        "OpenOptions",
        "set_permissions",
    ] {
        if !find_word(&code, &format!("tokio::fs::{w}")).is_empty() {
            hits.push("tokio::fs");
            break;
        }
    }
    for h in hits {
        out.push(format!(
            "{path}: file write {h} outside its files (rule 11)"
        ));
    }
}

/// `code` without its `#[cfg(test)] mod … { … }` blocks: test code makes its own temp folders.
fn without_test_modules(code: &str) -> String {
    let mut code = code.to_string();
    while let Some(at) = code.find("#[cfg(test)]") {
        let after = code[at + "#[cfg(test)]".len()..].trim_start();
        let is_mod = after.starts_with("mod ") || after.starts_with("pub mod ");
        let Some(open) = code[at..].find('{').map(|i| at + i) else {
            break;
        };
        let semicolon = code[at..].find(';').map(|i| at + i);
        if !is_mod || semicolon.is_some_and(|s| s < open) {
            // An attribute on something else, or `mod x;`: keep the code, drop the attribute.
            code.replace_range(at..at + "#[cfg(test)]".len(), "");
            continue;
        }
        let c: Vec<char> = code.chars().collect();
        let open_c = code[..open].chars().count();
        let Some(close_c) = closing(&c, open_c) else {
            break;
        };
        let close = c[..=close_c].iter().map(|ch| ch.len_utf8()).sum::<usize>();
        code.replace_range(at..close, "");
    }
    code
}

/// Rule 12: an owner's `replay` entry point is called only from `src/slices/restore/` (and from test code). No file
/// is exempt: the owners commit a replayed entry through `Locked::commit_replayed`, which refuses at run time outside
/// a restore's build.
fn rule12(path: &str, code: &str, out: &mut Vec<String>) {
    if path.starts_with("src/slices/restore/") {
        return;
    }
    let code = without_test_modules(code);
    // A restore's build: the only store on which replayed entries may be committed.
    if code.contains("::open_for_restore(") || code.contains(".open_for_restore(") {
        out.push(format!(
            "{path}: open_for_restore( outside src/slices/restore/ (rule 12)"
        ));
    }
    if code.contains(".replay(") {
        out.push(format!(
            "{path}: .replay( outside src/slices/restore/ (rule 12)"
        ));
    }
}

/// Rule 13: `live_session` is a projection and writes nothing. Its code calls only `changes`, `subscribe_changes` and
/// `clone` on `records`, and names no write path (`Writable`, `.write(`, a store's `db.lock(`).
fn rule13(path: &str, code: &str, out: &mut Vec<String>) {
    if !path.starts_with("src/slices/live_session/") {
        return;
    }
    let code = without_test_modules(code);
    const READS: [&str; 3] = ["changes", "subscribe_changes", "clone"];
    let mut rest = code.as_str();
    while let Some(at) = rest.find("records.") {
        let before = rest[..at].chars().next_back();
        let after = &rest[at + "records.".len()..];
        rest = after;
        if before.is_some_and(|c| c.is_alphanumeric() || c == '_') {
            continue;
        }
        let method: String = after
            .chars()
            .take_while(|c| c.is_alphanumeric() || *c == '_')
            .collect();
        if !READS.contains(&method.as_str()) {
            out.push(format!(
                "{path}: records.{method} in live_session, which only reads (rule 13)"
            ));
        }
    }
    for write in ["Writable", ".write(", "db.lock("] {
        if code.contains(write) {
            out.push(format!(
                "{path}: {write} in live_session, which writes nothing (rule 13)"
            ));
        }
    }
}
