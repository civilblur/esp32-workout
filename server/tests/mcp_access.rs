//! The MCP token owner (`slices::mcp_access`): made, listed, used and removed. Here and not in the slice: a web session
//! needs `accounts` and its `streams`, an edge `mcp_access` does not have (boundary rule 1 reads test code too).

mod common;

use common::{T0, TestApp};
use workoutd::ids::sha256_hex;
use workoutd::slices::accounts::WebSession;
use workoutd::slices::accounts::seams::web_session;
use workoutd::slices::db::seams::with_connection;
use workoutd::slices::mcp_access::{AccessError, MAX_TOKENS, NewToken, TOKEN_PREFIX};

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
    let other = access.create(&who, "Claude").unwrap();
    assert_ne!(made.token, other.token);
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
}
