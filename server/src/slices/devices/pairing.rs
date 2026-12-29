//! The one active pairing code (R25, R26, R40). Kept in memory only; never logged.

use rand::Rng;
use std::sync::Mutex;

pub(super) const CODE_MS: i64 = 600_000;
const MAX_WRONG: u32 = 5;

struct ActiveCode {
    code: String,
    /// The web session that asked for it: the code is good only while that session is.
    session_hash: String,
    expires_at_ms: i64,
    wrong: u32,
}

#[derive(Default)]
pub(super) struct Pairing {
    active: Mutex<Option<ActiveCode>>,
}

/// Constant-time equality (R40).
fn same(a: &str, b: &str) -> bool {
    a.len() == b.len()
        && a.bytes()
            .zip(b.bytes())
            .fold(0u8, |acc, (x, y)| acc | (x ^ y))
            == 0
}

impl Pairing {
    pub(super) fn new() -> Pairing {
        Pairing::default()
    }

    /// A new 6-digit code, replacing any older one; returns it with its expiry.
    pub(super) fn issue(&self, session_hash: &str, now_ms: i64) -> (String, i64) {
        let code = format!("{:06}", rand::rng().random_range(0..1_000_000));
        let expires = now_ms + CODE_MS;
        let mut a = self.active.lock().unwrap_or_else(|e| e.into_inner());
        *a = Some(ActiveCode {
            code: code.clone(),
            session_hash: session_hash.to_string(),
            expires_at_ms: expires,
            wrong: 0,
        });
        (code, expires)
    }

    /// The right code is consumed and names the session that issued it; the caller checks that the session is
    /// still live. A wrong code counts; the 5th wrong one voids the code.
    pub(super) fn redeem(&self, code: &str, now_ms: i64) -> Option<String> {
        let mut a = self.active.lock().unwrap_or_else(|e| e.into_inner());
        let active = a.as_mut()?;
        if now_ms > active.expires_at_ms {
            *a = None;
            return None;
        }
        if same(&active.code, code) {
            return a.take().map(|c| c.session_hash);
        }
        active.wrong += 1;
        if active.wrong >= MAX_WRONG {
            *a = None;
        }
        None
    }
}
