//! Owner of `devices` and the one pairing code in memory (R23, R25, R26, R38): codes, pairing, the device
//! credential, the list and revocation.
//!
//! Lock order: store, then the pairing code (or the stream hub).

mod pairing;
pub mod seams;
mod store;

pub use store::DeviceRow;

use crate::clock::Clock;
use crate::ids::{random_hex, sha256_hex};
use crate::slices::accounts::{SessionHash, WebSession};
use crate::slices::db::{
    Change, Credential, LoggedChange, Owner, Reader, Store, StoreError, sealed,
};
use crate::slices::streams::Streams;
use pairing::Pairing;
use serde_json::json;
use std::sync::Arc;

/// A paired device, as `authenticate` found it. Only this slice makes one.
#[derive(Debug, Clone)]
pub struct DeviceAuth {
    device_id: i64,
}

impl DeviceAuth {
    pub fn device_id(&self) -> i64 {
        self.device_id
    }
}

impl sealed::Sealed for DeviceAuth {}

impl Credential for DeviceAuth {
    /// Still paired (not revoked). A device token does not expire.
    fn is_live(&self, r: &Reader<'_>, _now_ms: i64) -> Result<bool, StoreError> {
        store::is_live(r.conn(), self.device_id)
    }
    fn id_scope(&self) -> String {
        format!("device:{}", self.device_id)
    }
}

#[derive(Debug)]
pub enum DeviceError {
    /// The name is not 1–64 characters.
    BadName,
    /// Wrong or expired code, or its web session ended.
    BadCode,
    Unauthorized,
    Store(StoreError),
}

impl From<StoreError> for DeviceError {
    fn from(e: StoreError) -> Self {
        DeviceError::Store(e)
    }
}

pub struct Devices {
    db: Arc<Store>,
    clock: Arc<dyn Clock>,
    streams: Arc<Streams>,
    pairing: Pairing,
}

impl Devices {
    pub fn new(db: Arc<Store>, clock: Arc<dyn Clock>, streams: Arc<Streams>) -> Devices {
        Devices {
            db,
            clock,
            streams,
            pairing: Pairing::new(),
        }
    }

    /// A new pairing code for `who`'s session, replacing any older one: under the store lock, so a session that has
    /// ended cannot replace the active code.
    pub fn issue_code(&self, who: &WebSession) -> Result<(String, i64), DeviceError> {
        let now = self.clock.now_ms();
        let conn = self.db.lock();
        if !who.is_live(&Reader::new(&conn), now)? {
            return Err(DeviceError::Unauthorized);
        }
        Ok(self.pairing.issue(who.session_hash(), now))
    }

    /// Trades a code for a device token: the name first (a bad name does not count as a wrong code), then under one
    /// lock the code redeemed (a wrong one counts; the 5th voids it), its session checked and the device made, so no
    /// logout, password change or removal comes in between.
    pub fn pair(&self, code: &str, name: &str) -> Result<(String, i64), DeviceError> {
        if !(1..=64).contains(&name.chars().count()) {
            return Err(DeviceError::BadName);
        }
        let now = self.clock.now_ms();
        let token = random_hex(32);
        let hash = sha256_hex(&token);
        let id = self.db.lock().write(now, |tx| {
            let session = self.pairing.redeem(code, now).ok_or(DeviceError::BadCode)?;
            if !SessionHash::new(session).is_live(&Reader::new(tx), now)? {
                return Err(DeviceError::BadCode);
            }
            let id = store::create(tx, name, &hash, now)?;
            let change = Change {
                owner: Owner::Devices,
                kind: "paired",
                by: "pairing".into(),
                body: json!({"id": id, "name": name, "token_hash": hash, "created_at_ms": now}),
            };
            Ok((id, vec![change]))
        })?;
        Ok((token, id))
    }

    /// The paired device of a bearer token, if any; its `last_seen_ms` moves to now.
    pub fn authenticate(&self, bearer: &str) -> Result<Option<DeviceAuth>, StoreError> {
        let hash = sha256_hex(bearer);
        let now = self.clock.now_ms();
        let mut conn = self.db.lock();
        let Some(device_id) = store::by_token(&conn, &hash)? else {
            return Ok(None);
        };
        conn.bookkeeping(|b| store::touch(b, device_id, now))?;
        Ok(Some(DeviceAuth { device_id }))
    }

    pub fn name(&self, id: i64) -> Result<Option<String>, StoreError> {
        store::name(&self.db.lock(), id)
    }

    pub fn list(&self) -> Result<Vec<DeviceRow>, StoreError> {
        store::list(&self.db.lock())
    }

    /// False when there is no such device. `who` is checked again under the lock (spec G2). Revoking twice keeps the
    /// first time; the device's streams close.
    pub fn revoke(&self, who: &WebSession, id: i64) -> Result<bool, DeviceError> {
        let now = self.clock.now_ms();
        let mut conn = self.db.lock();
        let exists = conn.write(now, |tx| {
            if !who.is_live(&Reader::new(tx), now)? {
                return Err(DeviceError::Unauthorized);
            }
            let (exists, revoked) = store::revoke(tx, id, now)?;
            let changes = if revoked {
                vec![revoked_change(id, now, who.id_scope())]
            } else {
                Vec::new()
            };
            Ok((exists, changes))
        })?;
        if exists {
            self.streams.close_device(id);
        }
        Ok(exists)
    }

    /// Replays a `devices` change log entry (a restore): `paired` with its id, `revoked`.
    // Called by the restore slice (plan 1 Task 10); the allow goes then.
    #[allow(dead_code)]
    pub(in crate::slices) fn replay(&self, e: &LoggedChange) -> Result<(), StoreError> {
        let bad = |what: &str| StoreError::Internal(format!("change log entry {}: {what}", e.n));
        let b = &e.body;
        let id = b["id"].as_i64().ok_or_else(|| bad("no id"))?;
        self.db.lock().replay(e.n, |tx| match e.kind.as_str() {
            "paired" => store::insert_with_id(
                tx,
                id,
                b["name"].as_str().ok_or_else(|| bad("no name"))?,
                b["token_hash"]
                    .as_str()
                    .ok_or_else(|| bad("no token_hash"))?,
                b["created_at_ms"].as_i64().unwrap_or(0),
            ),
            "revoked" => store::revoke(tx, id, b["at_ms"].as_i64().unwrap_or(0)).map(|_| ()),
            other => Err(bad(&format!("unknown kind {other}"))),
        })
    }
}

fn revoked_change(id: i64, at_ms: i64, by: String) -> Change {
    Change {
        owner: Owner::Devices,
        kind: "revoked",
        by,
        body: json!({"id": id, "at_ms": at_ms}),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::clock::FixedClock;
    use crate::slices::accounts::Accounts;
    use crate::slices::db::test_support::TestWho;
    use crate::slices::streams::Owner;

    const T0: i64 = 1_798_106_400_000;

    struct Fixture {
        accounts: Accounts,
        devices: Devices,
        streams: Arc<Streams>,
    }

    fn fixture() -> Fixture {
        let db = Arc::new(Store::open_in_memory().unwrap());
        let clock = Arc::new(FixedClock::new(T0));
        let streams = Arc::new(Streams::new(db.clone(), clock.clone()));
        let accounts = Accounts::new(
            db.clone(),
            clock.clone(),
            streams.clone(),
            Some("t".repeat(16)),
        )
        .unwrap();
        let devices = Devices::new(db, clock, streams.clone());
        Fixture {
            accounts,
            devices,
            streams,
        }
    }

    fn logged_fixture(name: &str) -> Fixture {
        let db = crate::slices::db::test_support::logged_store(name);
        let clock = Arc::new(FixedClock::new(T0));
        let streams = Arc::new(Streams::new(db.clone(), clock.clone()));
        let accounts = Accounts::new(
            db.clone(),
            clock.clone(),
            streams.clone(),
            Some("t".repeat(16)),
        )
        .unwrap();
        let devices = Devices::new(db, clock, streams.clone());
        Fixture {
            accounts,
            devices,
            streams,
        }
    }

    async fn owner(f: &Fixture) -> WebSession {
        let opened = f
            .accounts
            .setup("owner".into(), "secret1".into(), Some("t".repeat(16)), None)
            .await
            .unwrap();
        f.accounts.authenticate(&opened.token).unwrap().unwrap()
    }

    fn device_rows(d: &Devices) -> Vec<(i64, String, String, i64, Option<i64>)> {
        let l = d.db.lock();
        let mut st = l
            .prepare("SELECT id, name, token_hash, created_at_ms, revoked_at_ms FROM devices ORDER BY id")
            .unwrap();
        st.query_map([], |r| {
            Ok((r.get(0)?, r.get(1)?, r.get(2)?, r.get(3)?, r.get(4)?))
        })
        .unwrap()
        .map(|r| r.unwrap())
        .collect()
    }

    #[tokio::test]
    async fn pair_logs_paired_and_revoke_logs_revoked() {
        use crate::slices::db::{Owner as LogOwner, test_support::last_of};
        let f = logged_fixture("pair");
        let who = owner(&f).await;
        let (code, _) = f.devices.issue_code(&who).unwrap();
        let (token, id) = f.devices.pair(&code, "board").unwrap();
        let e = last_of(&f.devices.db, LogOwner::Devices, "paired");
        assert_eq!(e.body["id"], id);
        assert_eq!(e.body["name"], "board");
        assert_eq!(e.body["token_hash"], sha256_hex(&token));
        assert!(!e.body.to_string().contains(&token));
        assert!(f.devices.revoke(&who, id).unwrap());
        let e = last_of(&f.devices.db, LogOwner::Devices, "revoked");
        assert_eq!(e.body["id"], id);
        // Revoking again changes nothing and logs nothing.
        let before = crate::slices::db::test_support::logged(&f.devices.db).len();
        assert!(f.devices.revoke(&who, id).unwrap());
        assert_eq!(
            crate::slices::db::test_support::logged(&f.devices.db).len(),
            before
        );
    }

    #[tokio::test]
    async fn replay_of_devices_matches_the_original() {
        let f = logged_fixture("replay");
        let who = owner(&f).await;
        for name in ["one", "two"] {
            let (code, _) = f.devices.issue_code(&who).unwrap();
            f.devices.pair(&code, name).unwrap();
        }
        f.devices.revoke(&who, 1).unwrap();
        let fresh = Devices::new(
            Arc::new(Store::enforcing_for_tests().unwrap()),
            Arc::new(FixedClock::new(T0)),
            f.streams.clone(),
        );
        for e in crate::slices::db::test_support::logged(&f.devices.db) {
            if e.owner == crate::slices::db::Owner::Devices {
                fresh.replay(&e).unwrap();
            }
        }
        assert_eq!(device_rows(&fresh), device_rows(&f.devices));
    }

    #[tokio::test]
    async fn a_device_request_logs_nothing() {
        let f = logged_fixture("touch");
        let who = owner(&f).await;
        let (code, _) = f.devices.issue_code(&who).unwrap();
        let (token, _) = f.devices.pair(&code, "board").unwrap();
        let before = crate::slices::db::test_support::logged(&f.devices.db).len();
        assert!(f.devices.authenticate(&token).unwrap().is_some());
        assert_eq!(
            crate::slices::db::test_support::logged(&f.devices.db).len(),
            before
        );
    }

    #[tokio::test]
    async fn pair_refuses_a_code_whose_session_ended() {
        let f = fixture();
        let opened = f
            .accounts
            .setup("owner".into(), "secret1".into(), Some("t".repeat(16)), None)
            .await
            .unwrap();
        let who = f.accounts.authenticate(&opened.token).unwrap().unwrap();
        let (code, _) = f.devices.issue_code(&who).unwrap();
        f.accounts.logout(&opened.token).unwrap();
        assert!(matches!(
            f.devices.pair(&code, "board"),
            Err(DeviceError::BadCode)
        ));
        assert!(f.devices.list().unwrap().is_empty());
        // An ended session gets no new code either.
        assert!(matches!(
            f.devices.issue_code(&who),
            Err(DeviceError::Unauthorized)
        ));
    }

    #[tokio::test]
    async fn revoke_closes_the_device_streams() {
        let f = fixture();
        let opened = f
            .accounts
            .setup("owner".into(), "secret1".into(), Some("t".repeat(16)), None)
            .await
            .unwrap();
        let who = f.accounts.authenticate(&opened.token).unwrap().unwrap();
        let (code, _) = f.devices.issue_code(&who).unwrap();
        let (token, id) = f.devices.pair(&code, "board").unwrap();
        let device = f.devices.authenticate(&token).unwrap().unwrap();
        let mut place = f.streams.open(Owner::Device(id), &device).unwrap();
        let other = f
            .streams
            .open(Owner::Device(id + 1), &TestWho::live())
            .unwrap();
        assert!(f.devices.revoke(&who, id).unwrap());
        assert!(
            place
                .ended
                .try_recv()
                .is_err_and(|e| e == tokio::sync::oneshot::error::TryRecvError::Closed)
        );
        assert_eq!(f.streams.open_streams(), 1);
        drop(other);
        assert!(f.devices.authenticate(&token).unwrap().is_none());
        assert!(!f.devices.revoke(&who, id + 100).unwrap());
    }

    #[tokio::test]
    async fn revoke_rechecks_the_session() {
        let f = fixture();
        let opened = f
            .accounts
            .setup("owner".into(), "secret1".into(), Some("t".repeat(16)), None)
            .await
            .unwrap();
        let who = f.accounts.authenticate(&opened.token).unwrap().unwrap();
        let (code, _) = f.devices.issue_code(&who).unwrap();
        let (token, id) = f.devices.pair(&code, "board").unwrap();
        // The session ends after the request passed auth: the device stays paired.
        f.accounts.logout(&opened.token).unwrap();
        assert!(matches!(
            f.devices.revoke(&who, id),
            Err(DeviceError::Unauthorized)
        ));
        assert!(f.devices.authenticate(&token).unwrap().is_some());
        assert!(!f.devices.list().unwrap()[0].revoked);
    }
}
