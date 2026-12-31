//! The slice boundaries (spec "Dependency rules"): each rule on a passing and a failing fixture, then the server's
//! own sources. A new table needs an owner in `boundaries::OWNERS`.

mod boundaries;

use boundaries::{SourceFile, check, string_literals, strip_comments};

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
    // The slices root's own items are for the adapters only.
    passes(
        "src/config.rs",
        "use crate::slices::Slices;\nuse crate::slices::HaConfig;",
    );
    fails(
        "src/slices/records/mod.rs",
        "use crate::slices::Slices;",
        "(rule 1)",
        "records may not use the slices root's Slices",
    );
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
        r#"use rusqlite::Connection; fn f(c: &WriteTx<'_>) { c.execute("UPDATE records SET hidden = 1", []).unwrap(); c.execute_batch("BEGIN").unwrap(); }"#,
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

/// SQLite reads SQL in any case (code review finding 1): the reviewer's four planted literals fail.
#[test]
fn rules3_and_4_read_sql_in_any_case() {
    fails(
        "src/slices/stats/mod.rs",
        r#"const Q: &str = "select count(*) from records";"#,
        "(rule 4)",
        "select count(*) from records",
    );
    fails(
        "src/slices/stats/mod.rs",
        r#"const Q: &str = "select count(*) from records";"#,
        "(rule 3)",
        "names table records outside src/slices/records/store.rs",
    );
    fails(
        "src/slices/records/store.rs",
        r#"const Q: &str = "select token_hash from devices";"#,
        "(rule 3)",
        "names table devices outside src/slices/devices/store.rs",
    );
    fails(
        "src/slices/records/mod.rs",
        r#"const Q: &str = "Select * From devices";"#,
        "(rule 4)",
        "Select * From devices",
    );
    fails(
        "src/slices/records/mod.rs",
        r#"fn f(c: &C) { c.execute_batch("begin immediate").unwrap(); }"#,
        "(rule 4)",
        "begin immediate",
    );
    for text in [
        "insert into x values (1)",
        "Update records Set hidden = 1",
        "delete from records",
        "create table x (a)",
        "drop table x",
        "commit",
        "pragma user_version",
    ] {
        fails(
            "src/slices/records/mod.rs",
            &format!("const Q: &str = \"{text}\";"),
            "(rule 4)",
            text,
        );
    }
    // Prose that starts like SQL stays prose.
    passes(
        "src/slices/records/mod.rs",
        r#"const A: &str = "Update the list"; const B: &str = "select a routine"; const C: &str = "delete it?"; const D: &str = "created from the seed";"#,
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
    // A store's function re-exported would hand out the slice's writes (code review finding 3); a type is fine.
    fails(
        "src/slices/devices/mod.rs",
        "mod store;\npub use store::create;",
        "(rule 5)",
        "pub use store::create",
    );
    fails(
        "src/slices/devices/mod.rs",
        "mod store;\npub(crate) use self::store::{DeviceRow, revoke};",
        "(rule 5)",
        "pub use store::revoke",
    );
    passes(
        "src/slices/devices/mod.rs",
        "mod store;\npub use store::DeviceRow;\nuse store::create;",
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

/// Relative paths and an alias of the crate reach a module as `crate::` does (code review finding 2).
#[test]
fn relative_paths_and_a_crate_alias_are_edges_too() {
    fails(
        "src/day.rs",
        "use super::slices::db::Store;",
        "(rule 8)",
        "crate::slices",
    );
    fails(
        "src/mcp/tools.rs",
        "use super::slices::accounts::Accounts;",
        "(rule 1)",
        "mcp may not use accounts",
    );
    fails(
        "src/mcp/rpc/x.rs",
        "use super::super::slices::records::Records;",
        "(rule 1)",
        "mcp may not use records",
    );
    fails(
        "src/mcp/tools.rs",
        "use super::api::AppState;",
        "(rule 8)",
        "crate::api",
    );
    fails(
        "src/slices/records/mod.rs",
        "use crate as c; fn f() { c::slices::accounts::x(); }",
        "(rule 2)",
        "an alias of crate",
    );
    fails(
        "src/mcp/tools.rs",
        "extern crate self as c;",
        "(rule 2)",
        "an alias of crate",
    );
    passes(
        "src/api/sync.rs",
        "use super::AppState;\nuse super::extract::JsonBody;",
    );
    passes(
        "src/mcp/tools.rs",
        "use super::rpc::Reply; fn f(supers: u8) {}",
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

/// Rule 4 in lower or mixed case takes a bare keyword only with SQL around it, so prose stays prose (expert
/// re-review R1). Upper case keeps the keyword rule.
#[test]
fn rule4_lets_prose_that_starts_with_a_keyword_pass() {
    for text in [
        "update a set by hiding it",
        "Select an exercise from the list",
        "sets come from records",
        "End of the list",
        "Begin a session",
        "end of stream",
        "release the slot",
        "commit failed",
        "vacuum cleaner",
        "pulled into devices on sync",
        "rollback the change by hand",
        "savepoint reached twice",
        "pragma is a word",
        // `begin` or `end` alone in lower or mixed case, and statements without their shape (plan 2 review 10).
        "End",
        "begin",
        "Begin",
        "end",
        "delete from the list",
        "Delete from here on",
        "Create index card",
        "create table plans for the week",
        "with x as (see below) select one",
    ] {
        passes(
            "src/slices/records/mod.rs",
            &format!("const P: &str = \"{text}\";"),
        );
    }
    for text in [
        "Begin Immediate",
        "begin exclusive transaction",
        "begin transaction;",
        "end transaction",
        "commit transaction",
        "commit",
        "Commit",
        "rollback",
        "vacuum",
        "rollback to savepoint s1",
        "savepoint s1",
        "release savepoint s1",
        "release s1",
        "pragma user_version",
        "pragma user_version = 3",
        "pragma table_info(records)",
        "vacuum into ?1",
        "delete from records",
        "delete from records;",
        "delete from records where id = ?1",
        "Delete From devices Returning id",
        "create index records_kind on records(kind)",
        "create table t (a integer)",
        "create unique index i on records (id)",
        "drop table records",
        "with t as (select 1) delete from records where id in t",
        "Update records Set hidden = 1",
        "update or replace records set hidden = 1",
        "select token_hash from devices",
        "select a, b from x",
        "Select * From devices",
    ] {
        fails(
            "src/slices/records/mod.rs",
            &format!("const Q: &str = \"{text}\";"),
            "(rule 4)",
            text,
        );
    }
    // Upper case: today's rule (the keyword and whitespace or the end); a lone keyword too.
    for text in ["BEGIN a session", "END", "COMMIT", "VACUUM"] {
        fails(
            "src/slices/records/mod.rs",
            &format!("const Q: &str = \"{text}\";"),
            "(rule 4)",
            text,
        );
    }
}

/// Rule 3 reads a quoted table name and a schema prefix; rule 2 refuses `crate::{self as c}` (expert re-review R2).
#[test]
fn quoted_tables_schema_prefixes_and_a_grouped_crate_alias_are_caught() {
    for q in [
        r#"SELECT x FROM \"devices\""#,
        "SELECT x FROM `devices`",
        "SELECT x FROM [devices]",
        "SELECT x FROM main.devices",
        "SELECT x FROM temp.devices",
        r#"SELECT x FROM main.\"devices\""#,
        "select x from Main.Devices",
    ] {
        fails(
            "src/slices/records/store.rs",
            &format!("const Q: &str = \"{q}\";"),
            "(rule 3)",
            "names table devices",
        );
        passes(
            "src/slices/devices/store.rs",
            &format!("const Q: &str = \"{q}\";"),
        );
    }
    fails(
        "src/slices/records/store.rs",
        "const Q: &str = r#\"INSERT INTO \"devices\" (x) VALUES (1)\"#;",
        "(rule 3)",
        "names table devices",
    );
    fails(
        "src/slices/records/mod.rs",
        "use crate::{self as c}; fn f() { c::slices::accounts::x(); }",
        "(rule 2)",
        "an alias of crate",
    );
    fails(
        "src/mcp/tools.rs",
        "use crate::{clock, self as c};",
        "(rule 2)",
        "an alias of crate",
    );
    passes("src/mcp/tools.rs", "use crate::{clock, ids};");
    passes(
        "src/slices/devices/store.rs",
        r#"const Q: &str = "SELECT x FROM main.devices_old";"#,
    );
}

#[test]
fn rule9_refuses_a_transaction_or_query_only_outside_db() {
    let store = "src/slices/records/store.rs";
    fails(
        store,
        "fn f(c: &mut Connection) { let tx = c.transaction().unwrap(); tx.commit().unwrap(); }",
        "rule 9",
        ".transaction(",
    );
    fails(
        store,
        r#"fn f(c: &Connection) { c.execute_batch("PRAGMA query_only = 0").unwrap(); }"#,
        "rule 9",
        "query_only",
    );
    fails(
        store,
        "fn f(c: &Connection) { c.unchecked_transaction().unwrap(); }",
        "rule 9",
        ".unchecked_transaction(",
    );
    fails(
        "src/slices/records/mod.rs",
        "fn f(c: &mut Connection) { c.authorizer(None::<fn(AuthContext<'_>) -> Authorization>); }",
        "rule 9",
        ".authorizer(",
    );
    passes(
        "src/slices/db/mod.rs",
        r#"fn f(c: &mut Connection) { let tx = c.transaction().unwrap(); tx.execute_batch("PRAGMA query_only = 0").unwrap(); tx.commit().unwrap(); }"#,
    );
}

#[test]
fn rule10_refuses_a_write_without_writetx() {
    let store = "src/slices/records/store.rs";
    fails(
        store,
        r#"fn f(c: &Connection) { c.execute("UPDATE records SET hidden = 1", []).unwrap(); }"#,
        "rule 10",
        "fn f",
    );
    passes(
        store,
        r#"fn f(tx: &WriteTx<'_>) { tx.execute("UPDATE records SET hidden = 1", []).unwrap(); }"#,
    );
    passes(
        "src/slices/accounts/store.rs",
        r#"fn f(b: &Bookkeeping<'_>) { b.execute("DELETE FROM web_sessions", []).unwrap(); }"#,
    );
    // A read needs neither.
    passes(
        store,
        r#"fn f(c: &Connection) -> i64 { c.query_row("SELECT count(*) FROM records", [], |r| r.get(0)).unwrap() }"#,
    );
}

#[test]
fn rule10_sees_a_module_level_const() {
    let store = "src/slices/records/store.rs";
    fails(
        store,
        r#"const Q: &str = "UPDATE records SET hidden = 1"; fn f(c: &Connection) { c.execute(Q, []).unwrap(); }"#,
        "rule 10",
        "fn f",
    );
    passes(
        store,
        r#"const Q: &str = "UPDATE records SET hidden = 1"; fn f(tx: &WriteTx<'_>) { tx.execute(Q, []).unwrap(); }"#,
    );
}

#[test]
fn rule11_refuses_a_file_write_outside_its_files() {
    let file = "src/slices/records/mod.rs";
    fails(
        file,
        r#"fn f() { std::fs::write("x", b"y").unwrap(); }"#,
        "rule 11",
        "fs::write",
    );
    fails(
        file,
        r#"use std::fs as f; fn g() { f::write("x", b"y").unwrap(); }"#,
        "rule 11",
        "fs::write",
    );
    fails(
        file,
        r#"fn f() { std::fs::File::options().append(true).open("x").unwrap(); }"#,
        "rule 11",
        "File::options",
    );
    fails(
        file,
        r#"use std::fs::File as F; fn f() { F::create("x").unwrap(); }"#,
        "rule 11",
        "File::create",
    );
    fails(
        file,
        r#"async fn f() { tokio::fs::write("x", b"y").await.unwrap(); }"#,
        "rule 11",
        "tokio::fs",
    );
    passes(
        "src/slices/db/change_log.rs",
        r#"fn f() { std::fs::write("x", b"y").unwrap(); }"#,
    );
    // Test code makes its own temp folders.
    passes(
        file,
        "#[cfg(test)]\nmod tests { fn t() { std::fs::create_dir_all(\"x\").unwrap(); } }",
    );
    // A test file is skipped only when its parent declares it `#[cfg(test)] mod`, never by its name alone.
    let declared = |parent: &str, decl: &str, child: &str, text: &str| {
        check(
            &[SourceFile::new(parent, decl), SourceFile::new(child, text)],
            &[],
        )
    };
    assert!(
        declared(
            "src/slices/db/mod.rs",
            "#[cfg(test)]\npub(in crate::slices) mod test_support;",
            "src/slices/db/test_support.rs",
            r#"fn t() { std::fs::create_dir_all("x").unwrap(); }"#,
        )
        .is_empty()
    );
    assert!(
        declared(
            "src/slices/restore/mod.rs",
            "#[cfg(test)]\nmod tests;",
            "src/slices/restore/tests.rs",
            r#"fn t() { std::fs::write("x", b"y").unwrap(); }"#,
        )
        .is_empty()
    );
    let undeclared = declared(
        "src/slices/restore/mod.rs",
        "mod tests;",
        "src/slices/restore/tests.rs",
        r#"fn t() { std::fs::write("x", b"y").unwrap(); }"#,
    );
    assert!(
        undeclared.iter().any(|m| m.contains("rule 11")),
        "{undeclared:?}"
    );
    fails(
        file,
        r#"fn f() { std::fs::hard_link("a", "b").unwrap(); }"#,
        "rule 11",
        "fs::hard_link",
    );
    fails(
        file,
        r#"fn f() { std::os::unix::fs::symlink("a", "b").unwrap(); }"#,
        "rule 11",
        "symlink",
    );
    // A read is not a write.
    passes(
        file,
        r#"fn f() -> String { std::fs::read_to_string("x").unwrap() }"#,
    );
}

#[test]
fn rule12_refuses_replay_outside_restore() {
    fails(
        "src/slices/training/mod.rs",
        "fn f(records: &Records, e: &LoggedChange) { records.replay(&e, None).unwrap(); }",
        "rule 12",
        ".replay(",
    );
    passes(
        "src/slices/restore/mod.rs",
        "fn f(records: &Records, e: &LoggedChange) { records.replay(&e, None).unwrap(); }",
    );
    passes(
        "src/slices/training/mod.rs",
        "pub(in crate::slices) fn replay(&self, e: &LoggedChange) -> Result<(), StoreError> { Ok(()) }",
    );
    // An owner file that defines its own `fn replay` is not exempt: calling `.replay(` on a live path fails.
    fails(
        "src/slices/records/mod.rs",
        "pub(in crate::slices) fn replay(&self, e: &LoggedChange) -> Result<(), StoreError> { Ok(()) }\n\
         fn edit(&self, e: &LoggedChange) { self.db.lock().replay(e.n, |tx| Ok(())).unwrap(); }",
        "rule 12",
        ".replay(",
    );
    // A restore's build is opened only by the restore slice.
    fails(
        "src/slices/records/mod.rs",
        "fn f(p: &Path) { let s = Store::open_for_restore(p, None, \"w\").unwrap(); }",
        "rule 12",
        "open_for_restore(",
    );
    passes(
        "src/slices/restore/mod.rs",
        "fn f(p: &Path) { let s = Store::open_for_restore(p, None, \"w\").unwrap(); }",
    );
    passes(
        "src/slices/db/mod.rs",
        "pub(in crate::slices) fn open_for_restore(path: &Path) -> Result<Store, StoreError> { todo!() }",
    );
    // Its own unit tests may.
    passes(
        "src/slices/records/mod.rs",
        "#[cfg(test)]\nmod tests { fn t(r: &Records, e: &LoggedChange) { r.replay(e, None).unwrap(); } }",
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
fn rules_are_kernel_code_every_slice_may_use() {
    passes(
        "src/slices/live_session/mod.rs",
        "use crate::rules::counted::is_readable_exercise;",
    );
    passes(
        "src/slices/stats/history.rs",
        "use crate::rules::counted::is_session_shown;",
    );
    fails(
        "src/rules/counted.rs",
        "use crate::slices::records::Records;",
        "(rule 8)",
        "names crate::slices",
    );
}

#[test]
fn rule13_lets_live_session_only_read_records() {
    passes(
        "src/slices/live_session/mod.rs",
        "fn f(&self) { let rx = self.records.subscribe_changes(); let p = self.records.changes(0, 500, None); }",
    );
    for call in [
        "self.records.push(&req)",
        "self.records.edit(who, plan)",
        "records.write_web(who, w)",
    ] {
        fails(
            "src/slices/live_session/mod.rs",
            &format!("fn f(&self) {{ {call}; }}"),
            "rule 13",
            "records.",
        );
    }
    fails(
        "src/slices/live_session/index.rs",
        "fn f(db: &Store) { let l = db.lock(); }",
        "rule 13",
        "db.lock(",
    );
    // Another slice is not bound by it.
    passes(
        "src/slices/stats/mod.rs",
        "fn f(&self) { self.records.max_change_no(); }",
    );
}
