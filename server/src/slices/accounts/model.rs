//! The pure rules of the accounts owner: user names and passwords (R24), the setup token's comparison and the login
//! limiter (R25, R49).

use super::AccountError;
use std::collections::HashMap;
use std::sync::Mutex;

const WINDOW_MS: i64 = 900_000;
const MAX_FAILURES: usize = 5;

/// R24's user-name shape; a name that fails it cannot exist. Not dots only: a browser folds `.` and `..` out of
/// `/accounts/{name}`, so such an account could not be removed (W43).
pub(super) fn name_is_possible(name: &str) -> bool {
    (1..=32).contains(&name.chars().count())
        && name
            .chars()
            .all(|ch| ch.is_ascii_lowercase() || ch.is_ascii_digit() || "_.-".contains(ch))
        && name.chars().any(|ch| ch != '.')
}

/// Lowercases the name, then checks name and password (R24); returns the lowercased name.
pub(super) fn check_credentials(username: &str, password: &str) -> Result<String, AccountError> {
    let name = username.to_lowercase();
    if !name_is_possible(&name) {
        return Err(AccountError::BadUsername);
    }
    check_password(password)?;
    Ok(name)
}

pub(super) fn check_password(password: &str) -> Result<(), AccountError> {
    if !(6..=128).contains(&password.chars().count()) {
        return Err(AccountError::BadPassword);
    }
    Ok(())
}

/// Equal-length-first, then a constant-time fold (R40).
pub(super) fn constant_time_eq(a: &str, b: &str) -> bool {
    a.len() == b.len()
        && a.bytes()
            .zip(b.bytes())
            .fold(0u8, |acc, (x, y)| acc | (x ^ y))
            == 0
}

/// At most 5 login attempts per lowercased user name in a sliding 15 minutes (R25, R49). An attempt is
/// recorded before its password is verified, so concurrent guesses cannot exceed the limit. Names of existing
/// accounts are kept apart from the rest and never dropped, so made-up names cannot reset an account's lockout.
#[derive(Default)]
pub struct LoginLimiter {
    names: Mutex<Names>,
}

#[derive(Default)]
struct Names {
    /// Existing accounts: bounded by their number.
    accounts: HashMap<String, Vec<i64>>,
    /// Names no account has: capped.
    unknown: HashMap<String, Vec<i64>>,
}

/// The most unknown user names the limiter remembers; the least recently tried are dropped first.
const MAX_UNKNOWN: usize = 1024;

impl LoginLimiter {
    pub fn new() -> LoginLimiter {
        LoginLimiter::default()
    }

    fn lock(&self) -> std::sync::MutexGuard<'_, Names> {
        self.names.lock().unwrap_or_else(|e| e.into_inner())
    }

    fn prune(map: &mut HashMap<String, Vec<i64>>, now_ms: i64) {
        map.retain(|_, v| {
            v.retain(|t| *t > now_ms - WINDOW_MS);
            !v.is_empty()
        });
    }

    /// Refuses (false) when the name already has 5 attempts in the window; otherwise records this one.
    /// `is_account` says whether an account has this name.
    pub fn try_begin(&self, user: &str, is_account: bool, now_ms: i64) -> bool {
        let mut guard = self.lock();
        let n = &mut *guard;
        Self::prune(&mut n.accounts, now_ms);
        Self::prune(&mut n.unknown, now_ms);
        let map = if is_account {
            // Attempts made before the account existed still count.
            if let Some(v) = n.unknown.remove(user) {
                n.accounts.entry(user.to_string()).or_default().extend(v);
            }
            &mut n.accounts
        } else {
            &mut n.unknown
        };
        if let Some(v) = map.get_mut(user) {
            if v.len() >= MAX_FAILURES {
                return false;
            }
            v.push(now_ms);
            return true;
        }
        if !is_account && map.len() >= MAX_UNKNOWN {
            let oldest = map
                .iter()
                .min_by_key(|(_, v)| v.last().copied().unwrap_or(i64::MIN))
                .map(|(k, _)| k.clone());
            if let Some(k) = oldest {
                map.remove(&k);
            }
        }
        map.insert(user.to_string(), vec![now_ms]);
        true
    }

    /// Gives back the attempt `try_begin` recorded at `now_ms` (an internal error, not a wrong guess).
    pub fn release(&self, user: &str, now_ms: i64) {
        let mut guard = self.lock();
        let n = &mut *guard;
        for map in [&mut n.accounts, &mut n.unknown] {
            if let Some(v) = map.get_mut(user) {
                if let Some(i) = v.iter().rposition(|t| *t == now_ms) {
                    v.remove(i);
                }
                if v.is_empty() {
                    map.remove(user);
                }
            }
        }
    }

    pub fn succeeded(&self, user: &str) {
        let mut n = self.lock();
        n.accounts.remove(user);
        n.unknown.remove(user);
    }

    pub fn len(&self) -> usize {
        let n = self.lock();
        n.accounts.len() + n.unknown.len()
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn limiter_map_is_capped_and_keeps_the_newest() {
        let l = LoginLimiter::new();
        for i in 0..3000 {
            assert!(l.try_begin(&format!("u{i}"), false, 1000 + i));
        }
        assert!(l.len() <= 1024, "{}", l.len());
        // the newest name is still tracked: 4 more tries fill it up to 5
        for _ in 0..4 {
            assert!(l.try_begin("u2999", false, 5000));
        }
        assert!(!l.try_begin("u2999", false, 5000));
    }

    #[test]
    fn limiter_release_and_success_free_slots() {
        let l = LoginLimiter::new();
        for _ in 0..5 {
            assert!(l.try_begin("a", true, 10));
        }
        assert!(!l.try_begin("a", true, 11));
        l.release("a", 10);
        assert!(l.try_begin("a", true, 12));
        l.succeeded("a");
        assert_eq!(l.len(), 0);
    }
}
