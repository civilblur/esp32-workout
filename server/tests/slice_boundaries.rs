//! The slice boundaries (spec "Dependency rules"): each rule on a passing and a failing fixture, then the server's
//! own sources. A new table needs an owner in `boundaries::OWNERS`.

mod boundaries;

use boundaries::{LEGACY, SourceFile, check, string_literals, strip_comments};

fn one(path: &str, text: &str) -> Vec<String> {
    check(&[SourceFile::new(path, text)], &[])
}

fn passes(path: &str, text: &str) {
    let v = one(path, text);
    assert!(v.is_empty(), "{path} should pass: {v:?}\n{text}");
}

/// Fails, and one message names the file, the rule and `has`.
fn fails(path: &str, text: &str, rule: &str, has: &str) {
    let v = one(path, text);
    assert!(
        v.iter()
            .any(|m| m.starts_with(&format!("{path}: ")) && m.contains(rule) && m.contains(has)),
        "{path} should fail {rule} with {has:?}: {v:?}\n{text}"
    );
}

#[test]
fn rule1_refuses_an_edge_not_in_the_graph() {
    fails(
        "src/slices/records/mod.rs",
        "use crate::slices::accounts::WebSession;",
        "(rule 1)",
        "src/slices/records/mod.rs: records may not use accounts",
    );
    fails(
        "src/slices/records/mod.rs",
        "fn f() { super::accounts::x(); }",
        "(rule 1)",
        "records may not use accounts",
    );
    fails(
        "src/mcp/tools.rs",
        "use crate::slices::records::Records;",
        "(rule 1)",
        "mcp may not use records",
    );
    passes("src/slices/records/mod.rs", "use crate::slices::db::Store;");
    passes(
        "src/slices/stats/mod.rs",
        "use crate::slices::records::Records;",
    );
    passes("src/config.rs", "use crate::slices::records::Records;");
    passes("src/slices/mod.rs", "use crate::slices::records::Records;");
    // A comment is not an edge.
    passes(
        "src/slices/records/mod.rs",
        "// crate::slices::accounts::X\n/* crate::slices::devices */",
    );
}

#[test]
fn rule2_refuses_grouped_aliased_bare_and_reexported_slice_paths() {
    let cases = [
        ("src/config.rs", "use crate::slices::{records, db};"),
        ("src/config.rs", "use crate::slices::*;"),
        ("src/config.rs", "use crate::{clock, slices::records};"),
        ("src/config.rs", "use crate::slices as s;"),
        ("src/config.rs", "use crate::slices::records as r;"),
        ("src/config.rs", "use crate::slices;"),
        (
            "src/slices/stats/mod.rs",
            "pub use crate::slices::records::Records;",
        ),
        (
            "src/slices/stats/mod.rs",
            "pub(crate) use crate::slices::records::Records;",
        ),
        (
            "src/slices/records/store.rs",
            "use super::super::accounts::X;",
        ),
    ];
    for (path, text) in cases {
        fails(path, text, "(rule 2)", "");
    }
    passes(
        "src/config.rs",
        "use crate::slices::records::{Records, PushError};",
    );
    passes(
        "src/slices/stats/mod.rs",
        "use crate::slices::records::Records as R;",
    );
    passes(
        "src/slices/records/mod.rs",
        "pub use conflict::{Version, wins};",
    );
    passes(
        "src/slices/records/store.rs",
        "use super::model::data_depth;",
    );
}

#[test]
fn rule3_refuses_a_table_outside_its_owners_store() {
    fails(
        "src/slices/devices/mod.rs",
        r#"fn f() { let q = "SELECT x FROM devices"; }"#,
        "(rule 3)",
        "names table devices outside src/slices/devices/store.rs",
    );
    fails(
        "src/config.rs",
        "const Q: &str = r#\"SELECT id\n    FROM   devices WHERE id = ?1\"#;",
        "(rule 3)",
        "names table devices",
    );
    fails(
        "src/slices/records/store.rs",
        r#"const Q: &str = "SELECT value FROM meta";"#,
        "(rule 3)",
        "names table meta outside src/slices/db/",
    );
    passes(
        "src/slices/devices/store.rs",
        r#"fn f() { let q = "SELECT x FROM devices"; }"#,
    );
    passes(
        "src/slices/db/mod.rs",
        r#"const Q: &str = "SELECT value FROM meta";"#,
    );
    passes("src/slices/devices/mod.rs", "// FROM devices\nfn f() {}");
    // A table name that only starts like one, and a non-table word after FROM.
    passes(
        "src/slices/devices/store.rs",
        r#"const Q: &str = "SELECT x FROM devices_old";"#,
    );
}

#[test]
fn rule3_lets_the_backup_read_every_table_and_write_none() {
    passes(
        "src/slices/db/backup.rs",
        r#"const Q: &str = "SELECT id, name FROM devices ORDER BY id";"#,
    );
    passes(
        "src/slices/db/backup.rs",
        r#"const Q: &str = "DELETE FROM meta WHERE key = 'db_id'";"#,
    );
    fails(
        "src/slices/db/backup.rs",
        r#"const Q: &str = "UPDATE devices SET name = ?1";"#,
        "(rule 3)",
        "names table devices",
    );
    fails(
        "src/slices/db/backup.rs",
        r#"const Q: &str = "DELETE FROM records";"#,
        "(rule 3)",
        "names table records",
    );
}

#[test]
fn rule4_refuses_sql_and_rusqlite_outside_store_files() {
    let bad = [
        (
            "src/slices/records/mod.rs",
            r#"fn f(s: &Store) { s.lock().execute("UPDATE records SET hidden = 1", []).unwrap(); }"#,
        ),
        (
            "src/slices/stats/mod.rs",
            r#"fn f(a: &str, b: &str) -> String { format!("SELECT {} FROM {}", a, b) }"#,
        ),
        ("src/slices/records/mod.rs", "use rusqlite::Connection;"),
        (
            "src/config.rs",
            r#"const Q: &str = "  PRAGMA user_version";"#,
        ),
        // A keyword alone, at the end of the literal (expert final check F2).
        (
            "src/slices/records/mod.rs",
            r#"fn f(c: &C) { c.execute_batch("BEGIN").unwrap(); }"#,
        ),
        (
            "src/slices/records/mod.rs",
            r#"fn f(c: &C) { c.execute_batch("VACUUM").unwrap(); }"#,
        ),
        (
            "src/slices/records/mod.rs",
            r#"fn f(c: &C) { c.execute_batch("COMMIT").unwrap(); }"#,
        ),
    ];
    for (path, text) in bad {
        fails(path, text, "(rule 4)", "");
    }
    passes(
        "src/slices/records/store.rs",
        r#"use rusqlite::Connection; fn f(c: &Connection) { c.execute("UPDATE records SET hidden = 1", []).unwrap(); c.execute_batch("BEGIN").unwrap(); }"#,
    );
    passes(
        "src/slices/db/mod.rs",
        r#"use rusqlite::Connection; const Q: &str = "PRAGMA user_version"; const B: &str = "VACUUM";"#,
    );
    passes(
        "src/slices/db/backup.rs",
        r#"fn f(a: &str) -> String { format!("SELECT {} FROM sqlite_schema", a) }"#,
    );
}

#[test]
fn rule4_lets_identifiers_that_start_like_sql_pass() {
    passes(
        "src/slices/records/mod.rs",
        r#"const A: &str = "updated_at_ms"; const B: &str = "create_entry"; const C: &str = "Update the list"; const D: &str = "SELECTED"; const E: &str = "WITHOUT";"#,
    );
    fails(
        "src/slices/records/mod.rs",
        r#"const A: &str = "UPDATE records SET";"#,
        "(rule 4)",
        "",
    );
}

#[test]
fn rule5_refuses_a_public_store_module() {
    fails(
        "src/slices/records/mod.rs",
        "pub mod store;",
        "(rule 5)",
        "pub mod store",
    );
    fails(
        "src/slices/records/mod.rs",
        "pub mod model;",
        "(rule 5)",
        "pub mod model",
    );
    fails(
        "src/slices/records/mod.rs",
        "pub(crate) mod store;",
        "(rule 5)",
        "pub mod store",
    );
    passes(
        "src/slices/records/mod.rs",
        "mod store;\nmod model;\npub mod seams;",
    );
}

#[test]
fn rule6_refuses_seams_in_src() {
    fails(
        "src/config.rs",
        "use crate::slices::records::seams::apply_versions;",
        "(rule 6)",
        "seams",
    );
    fails(
        "src/slices/stats/mod.rs",
        "use crate::slices::records::seams;",
        "(rule 6)",
        "seams",
    );
    fails("src/day.rs", "fn f() { seams::x(); }", "(rule 6)", "seams");
    passes("src/slices/records/mod.rs", "pub mod seams;");
    passes(
        "src/slices/records/seams.rs",
        "use super::store; pub fn f() {}",
    );
    passes(
        "src/slices/records/mod.rs",
        "// the seams are for tests\nfn f() {}",
    );
}

#[test]
fn rule7_refuses_a_table_without_an_owner() {
    let ok = SourceFile::new(
        "migrations/0001_init.sql",
        "CREATE TABLE meta (key TEXT PRIMARY KEY);\nCREATE TABLE records (id TEXT);",
    );
    assert!(check(&[], &[ok]).is_empty());
    let bad = SourceFile::new(
        "migrations/0009_x.sql",
        "CREATE TABLE IF NOT EXISTS widgets (id INTEGER PRIMARY KEY);",
    );
    let v = check(&[], &[bad]);
    assert!(
        v.iter().any(|m| m.starts_with("migrations/0009_x.sql: ")
            && m.contains("widgets")
            && m.contains("(rule 7)")),
        "{v:?}"
    );
}

#[test]
fn rule8_refuses_appstate_api_mcp_and_config_in_slices_and_slices_in_the_kernel() {
    fails(
        "src/mcp/tools.rs",
        "fn f(s: AppState) {}",
        "(rule 8)",
        "AppState",
    );
    fails(
        "src/mcp/tools.rs",
        "use crate::api::error::ApiError;",
        "(rule 8)",
        "crate::api",
    );
    fails(
        "src/slices/records/mod.rs",
        "use crate::api::error::ApiError;",
        "(rule 8)",
        "crate::api",
    );
    fails(
        "src/slices/records/mod.rs",
        "use crate::mcp::McpState;",
        "(rule 8)",
        "crate::mcp",
    );
    fails(
        "src/slices/records/mod.rs",
        "use crate::config::Config;",
        "(rule 8)",
        "crate::config",
    );
    fails(
        "src/slices/records/mod.rs",
        "fn f(s: &AppState) {}",
        "(rule 8)",
        "AppState",
    );
    fails(
        "src/day.rs",
        "use crate::slices::db::Store;",
        "(rule 8)",
        "crate::slices",
    );
    fails(
        "src/ids.rs",
        "use crate::api::AppState;",
        "(rule 8)",
        "crate::api",
    );
    passes("src/lib.rs", "pub mod api;\npub mod slices;\npub mod mcp;");
    passes("src/mcp/rpc.rs", "use crate::mcp::tools;");
    passes(
        "src/day.rs",
        "use crate::clock::Clock;\n// crate::slices is not named here",
    );
}

#[test]
fn legacy_files_are_exempt_from_rules_1_to_4_and_8() {
    // `src/store/` is on the list while it moves.
    passes(
        "src/store/records.rs",
        r#"use rusqlite::Connection; use crate::slices::accounts::X; use crate::slices; const Q: &str = "SELECT x FROM devices"; fn f(s: AppState) {}"#,
    );
    // Not from rules 5 and 6.
    fails(
        "src/api/sync.rs",
        "use crate::slices::records::seams;",
        "(rule 6)",
        "seams",
    );
}

#[test]
fn string_literals_reads_normal_and_raw_strings_and_skips_chars_and_comments() {
    let text = "let a = \"one\\\"  two\"; // \"not\"\nlet b = r#\"x \"y\"\n   z\"#; let c = '\"'; let d: &'static str = b\"q\"; /* \"no\" */";
    assert_eq!(string_literals(text), vec!["one\\\" two", "x \"y\" z", "q"]);
    assert_eq!(
        strip_comments("a // b\nc /* d /* e */ f */ g"),
        "a  \nc   g"
    );
}

fn walk(dir: &std::path::Path, ext: &str, out: &mut Vec<std::path::PathBuf>) {
    for e in std::fs::read_dir(dir).unwrap() {
        let p = e.unwrap().path();
        if p.is_dir() {
            walk(&p, ext, out);
        } else if p.extension().is_some_and(|x| x == ext) {
            out.push(p);
        }
    }
}

fn read_all(sub: &str, ext: &str) -> Vec<SourceFile> {
    let root = std::path::Path::new(env!("CARGO_MANIFEST_DIR"));
    let mut paths = Vec::new();
    walk(&root.join(sub), ext, &mut paths);
    paths.sort();
    paths
        .into_iter()
        .map(|p| SourceFile {
            path: p
                .strip_prefix(root)
                .unwrap()
                .to_string_lossy()
                .replace('\\', "/"),
            text: std::fs::read_to_string(&p).unwrap(),
        })
        .collect()
}

#[test]
fn the_server_keeps_its_slice_boundaries() {
    let files = read_all("src", "rs");
    assert!(files.len() > 20, "found only {} source files", files.len());
    let v = check(&files, &read_all("migrations", "sql"));
    assert!(v.is_empty(), "slice boundaries broken:\n{}", v.join("\n"));
}

#[test]
fn legacy_entries_name_existing_paths() {
    let root = std::path::Path::new(env!("CARGO_MANIFEST_DIR"));
    for e in LEGACY {
        assert!(
            root.join(e).exists(),
            "LEGACY names {e}, which is gone: remove it"
        );
    }
}
