//! The MCP token owner (`slices::mcp_access`): made, listed, used and removed. Here and not in the slice: a web session
//! needs `accounts` and its `streams`, an edge `mcp_access` does not have (boundary rule 1 reads test code too).

mod common;

use common::{T0, TestApp};
use workoutd::ids::sha256_hex;
use workoutd::slices::accounts::WebSession;
use workoutd::slices::accounts::seams::web_session;
use workoutd::slices::db::seams::with_connection;
use workoutd::slices::mcp_access::{
    AccessError, LAST_USED_GRAIN_MS, MAX_TOKENS, NewToken, TOKEN_PREFIX,
};

/// A server with its first account, and that account's web session and cookie token.
async fn app_with_session() -> (TestApp, WebSession, String) {
    let app = TestApp::unseeded();
    let pair = app.account_cookie().await;
    let token = pair.trim_start_matches("sibyl_session=").to_string();
    let who = web_session(&app.state.slices.accounts, &token);
    (app, who, token)
}

fn is_token_form(t: &str) -> bool {
    t.strip_prefix(TOKEN_PREFIX)
        .is_some_and(|h| h.len() == 64 && h.bytes().all(|b| matches!(b, b'0'..=b'9' | b'a'..=b'f')))
}

#[tokio::test]
async fn a_token_is_its_prefix_and_64_hex() {
    let (app, who, _) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    let made = access.create(&who, "Claude").unwrap();
    assert!(is_token_form(&made.token), "{}", made.token);
    assert_eq!(made.created_at_ms, T0);
    let other = access.create(&who, "Claude 2").unwrap();
    assert_ne!(made.token, other.token);
    // A live token's name is not taken twice.
    assert!(matches!(
        access.create(&who, "Claude"),
        Err(AccessError::NameTaken)
    ));
    let auth = access.authenticate(&made.token).unwrap().unwrap();
    assert_eq!(auth.token_id(), made.id);
}

#[tokio::test]
async fn only_the_hash_is_stored() {
    let (app, who, _) = app_with_session().await;
    let made = app.state.slices.mcp_access.create(&who, "Claude").unwrap();
    let text: Vec<String> = with_connection(&app.state.slices.db, |c| {
        let mut st = c
            .prepare("SELECT name, token_hash FROM mcp_tokens")
            .unwrap();
        st.query_map([], |r| Ok([r.get::<_, String>(0)?, r.get::<_, String>(1)?]))
            .unwrap()
            .flat_map(|r| r.unwrap())
            .collect()
    });
    let secret = &made.token[TOKEN_PREFIX.len()..];
    assert!(text.iter().all(|t| !t.contains(secret)), "{text:?}");
    assert!(text.contains(&sha256_hex(&made.token)));
}

#[tokio::test]
async fn a_removed_token_authenticates_nothing() {
    let (app, who, _) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    let made = access.create(&who, "Claude").unwrap();
    access.authenticate(&made.token).unwrap().unwrap();
    app.clock.advance(1000);
    assert!(access.revoke(&who, made.id).unwrap());
    assert!(access.authenticate(&made.token).unwrap().is_none());
    assert!(access.list().unwrap().is_empty());
    // Again: true, the first time kept. No such id: false.
    app.clock.advance(1000);
    assert!(access.revoke(&who, made.id).unwrap());
    let revoked: Option<i64> = with_connection(&app.state.slices.db, |c| {
        c.query_row(
            "SELECT revoked_at_ms FROM mcp_tokens WHERE id = ?1",
            [made.id],
            |r| r.get(0),
        )
        .unwrap()
    });
    assert_eq!(revoked, Some(T0 + 1000));
    assert!(!access.revoke(&who, made.id + 100).unwrap());
    // Not of the token's form (a device token's form among them): none.
    assert!(access.authenticate(&"a1".repeat(32)).unwrap().is_none());
    assert!(
        access
            .authenticate(&made.token.to_uppercase())
            .unwrap()
            .is_none()
    );
}

#[tokio::test]
async fn names_are_trimmed_and_checked() {
    let (app, who, _) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    assert_eq!(access.create(&who, "  Claude  ").unwrap().name, "Claude");
    for bad in ["", "   ", &"x".repeat(65), "a\u{0007}b"] {
        assert!(
            matches!(access.create(&who, bad), Err(AccessError::BadName)),
            "{bad:?}"
        );
    }
    assert_eq!(access.list().unwrap().len(), 1);
}

#[tokio::test]
async fn the_21st_live_token_is_refused() {
    let (app, who, _) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    let made: Vec<NewToken> = (0..MAX_TOKENS)
        .map(|i| access.create(&who, &format!("t{i}")).unwrap())
        .collect();
    assert!(matches!(
        access.create(&who, "one more"),
        Err(AccessError::TooMany)
    ));
    // A removed token makes room.
    access.revoke(&who, made[0].id).unwrap();
    access.create(&who, "one more").unwrap();
    let list = access.list().unwrap();
    assert_eq!(list.len(), MAX_TOKENS);
    assert_eq!(list[0].name, "t1");
    assert_eq!(list.last().unwrap().name, "one more");
}

#[tokio::test]
async fn create_needs_a_live_session() {
    let (app, who, cookie) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    app.state.slices.accounts.logout(&cookie).unwrap();
    assert!(matches!(
        access.create(&who, "Claude"),
        Err(AccessError::Unauthorized)
    ));
    assert!(access.list().unwrap().is_empty());
    assert!(matches!(
        access.revoke(&who, 1),
        Err(AccessError::Unauthorized)
    ));
}

#[tokio::test]
async fn authenticate_marks_the_last_use() {
    let (app, who, _) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    let made = access.create(&who, "Claude").unwrap();
    assert_eq!(access.list().unwrap()[0].last_used_ms, None);
    app.clock.advance(5000);
    access.authenticate(&made.token).unwrap().unwrap();
    assert_eq!(access.list().unwrap()[0].last_used_ms, Some(T0 + 5000));
    // At most once a minute: a call within it writes nothing.
    app.clock.advance(LAST_USED_GRAIN_MS - 1);
    access.authenticate(&made.token).unwrap().unwrap();
    assert_eq!(access.list().unwrap()[0].last_used_ms, Some(T0 + 5000));
    app.clock.advance(1);
    access.authenticate(&made.token).unwrap().unwrap();
    assert_eq!(
        access.list().unwrap()[0].last_used_ms,
        Some(T0 + 5000 + LAST_USED_GRAIN_MS)
    );
}

/// A second account `guest` / `secret2`, logged in: its web session and cookie token.
async fn guest(app: &TestApp, owner_cookie: &str) -> (WebSession, String) {
    let r = app
        .call(
            "POST",
            "/api/v1/accounts",
            Some(serde_json::json!({"username": "guest", "password": "secret2"})),
            &common::Auth::Cookie(owner_cookie.to_string()),
        )
        .await;
    assert_eq!(r.status, 201, "{}", r.text);
    let r = app
        .call(
            "POST",
            "/api/v1/login",
            Some(serde_json::json!({"username": "guest", "password": "secret2"})),
            &common::Auth::None,
        )
        .await;
    assert_eq!(r.status, 200, "{}", r.text);
    let pair = common::cookie_pair(&r.headers);
    let token = pair.trim_start_matches("sibyl_session=").to_string();
    (web_session(&app.state.slices.accounts, &token), token)
}

#[tokio::test]
async fn removing_an_account_ends_its_tokens() {
    let (app, owner, owner_cookie) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    let (guest_who, _) = guest(&app, &owner_cookie).await;
    let theirs = access.create(&guest_who, "guest's assistant").unwrap();
    let mine = access.create(&owner, "mine").unwrap();
    let auth = access.authenticate(&theirs.token).unwrap().unwrap();
    app.state.slices.accounts.remove(&owner, "guest").unwrap();
    assert!(access.authenticate(&theirs.token).unwrap().is_none());
    let names: Vec<String> = access.list().unwrap().into_iter().map(|t| t.name).collect();
    assert_eq!(names, ["mine"]);
    assert!(access.authenticate(&mine.token).unwrap().is_some());
    // The row went with the account (foreign key, cascade).
    let rows: i64 = with_connection(&app.state.slices.db, |c| {
        c.query_row("SELECT count(*) FROM mcp_tokens", [], |r| r.get(0))
            .unwrap()
    });
    assert_eq!(rows, 1);
    // A credential made before the removal is dead too, even when a new account takes the old id.
    let late = app
        .state
        .slices
        .accounts
        .create(&owner, "late".into(), "secret9".into())
        .await
        .unwrap();
    assert_eq!(late, "late");
    assert!(!workoutd::slices::mcp_access::seams::is_live(access, &auth));
}

#[tokio::test]
async fn a_password_change_ends_the_accounts_tokens() {
    let (app, owner, owner_cookie) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    let (guest_who, guest_cookie) = guest(&app, &owner_cookie).await;
    let theirs = access.create(&guest_who, "guest's").unwrap();
    let mine = access.create(&owner, "mine").unwrap();
    let r = app
        .call(
            "POST",
            "/api/v1/password",
            Some(serde_json::json!({"current_password": "secret2", "new_password": "secret3"})),
            &common::Auth::Cookie(guest_cookie),
        )
        .await;
    assert_eq!(r.status, 204, "{}", r.text);
    // As the account's other web sessions end, so do its MCP tokens; another account's stay.
    assert!(access.authenticate(&theirs.token).unwrap().is_none());
    assert!(access.authenticate(&mine.token).unwrap().is_some());
    let names: Vec<String> = access.list().unwrap().into_iter().map(|t| t.name).collect();
    assert_eq!(names, ["mine"]);
    // An ended token does not count against the 20.
    for i in 0..19 {
        access.create(&owner, &format!("t{i}")).unwrap();
    }
    assert_eq!(access.list().unwrap().len(), 20);
}

#[tokio::test]
async fn the_list_names_who_made_each_token() {
    let (app, owner, owner_cookie) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    let (guest_who, _) = guest(&app, &owner_cookie).await;
    access.create(&owner, "a").unwrap();
    access.create(&guest_who, "b").unwrap();
    let by: Vec<(String, String)> = access
        .list()
        .unwrap()
        .into_iter()
        .map(|t| (t.name, t.created_by))
        .collect();
    assert_eq!(
        by,
        [
            ("a".to_string(), "owner".to_string()),
            ("b".into(), "guest".into())
        ]
    );
}

#[tokio::test]
async fn without_foreign_keys_a_token_still_ends_with_its_account() {
    let (app, owner, owner_cookie) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    let (guest_who, _) = guest(&app, &owner_cookie).await;
    let theirs = access.create(&guest_who, "guest's").unwrap();
    let auth = access.authenticate(&theirs.token).unwrap().unwrap();
    // The server turns foreign keys on; this checks the owner's own check alone.
    with_connection(&app.state.slices.db, |c| {
        c.execute_batch("PRAGMA foreign_keys = OFF").unwrap()
    });
    app.state.slices.accounts.remove(&owner, "guest").unwrap();
    let rows: i64 = with_connection(&app.state.slices.db, |c| {
        c.query_row("SELECT count(*) FROM mcp_tokens", [], |r| r.get(0))
            .unwrap()
    });
    assert_eq!(rows, 1, "the row stays without the cascade");
    assert!(access.authenticate(&theirs.token).unwrap().is_none());
    assert!(!workoutd::slices::mcp_access::seams::is_live(access, &auth));
    // A new account given the removed one's id does not inherit the token.
    app.state
        .slices
        .accounts
        .create(&owner, "late".into(), "secret9".into())
        .await
        .unwrap();
    assert!(access.authenticate(&theirs.token).unwrap().is_none());
    assert!(!workoutd::slices::mcp_access::seams::is_live(access, &auth));
    assert!(access.list().unwrap().is_empty());
}

/// Security review (id reuse): a removed row's id is never given to a new token, and an old credential stays dead.
#[tokio::test]
async fn a_new_token_never_takes_an_old_tokens_id_or_life() {
    let (app, owner, owner_cookie) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    let (guest_who, _) = guest(&app, &owner_cookie).await;
    let old = access.create(&guest_who, "guest's").unwrap();
    let old_auth = access.authenticate(&old.token).unwrap().unwrap();
    let old_scope = workoutd::slices::mcp_access::seams::id_scope(&old_auth);
    // The account goes, and its row with it: the newest id is free again.
    app.state.slices.accounts.remove(&owner, "guest").unwrap();
    let new = access.create(&owner, "mine").unwrap();
    assert!(new.id > old.id, "id {} given again", new.id);
    let new_auth = access.authenticate(&new.token).unwrap().unwrap();
    assert_ne!(
        workoutd::slices::mcp_access::seams::id_scope(&new_auth),
        old_scope
    );
    assert!(!workoutd::slices::mcp_access::seams::is_live(
        access, &old_auth
    ));
    assert!(workoutd::slices::mcp_access::seams::is_live(
        access, &new_auth
    ));
}

/// A credential is bound to its token, not to a row id: with the row's id taken by another token (planted, as an
/// older database could have it), the old credential is still dead.
#[tokio::test]
async fn a_credential_is_its_token_not_its_row_id() {
    let (app, owner, _) = app_with_session().await;
    let access = &app.state.slices.mcp_access;
    let first = access.create(&owner, "first").unwrap();
    let auth = access.authenticate(&first.token).unwrap().unwrap();
    with_connection(&app.state.slices.db, |c| {
        c.execute(
            "UPDATE mcp_tokens SET token_hash = 'another token' WHERE id = ?1",
            [first.id],
        )
        .unwrap()
    });
    assert!(!workoutd::slices::mcp_access::seams::is_live(access, &auth));
}

#[tokio::test]
async fn create_logs_created_and_revoke_logs_revoked() {
    use workoutd::slices::db::Owner;
    let (app, dir) = TestApp::logged();
    let pair = app.account_cookie().await;
    let who = web_session(
        &app.state.slices.accounts,
        pair.trim_start_matches("sibyl_session="),
    );
    let access = &app.state.slices.mcp_access;
    let made = access.create(&who, "Claude").unwrap();
    let e = app
        .logged_entries(&dir)
        .into_iter()
        .rfind(|e| e.owner == Owner::McpAccess && e.kind == "created")
        .unwrap();
    assert_eq!(e.body["id"], made.id);
    assert_eq!(e.body["name"], "Claude");
    assert_eq!(e.body["token_hash"], sha256_hex(&made.token));
    assert!(!e.body.to_string().contains(&made.token));
    // A call with the token logs nothing.
    let before = app.logged_entries(&dir).len();
    access.authenticate(&made.token).unwrap().unwrap();
    assert_eq!(app.logged_entries(&dir).len(), before);
    assert!(access.revoke(&who, made.id).unwrap());
    let e = app.logged_entries(&dir).pop().unwrap();
    assert_eq!((e.owner, e.kind.as_str()), (Owner::McpAccess, "revoked"));
    assert_eq!(e.body["id"], made.id);
}
