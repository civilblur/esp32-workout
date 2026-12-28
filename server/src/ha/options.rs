//! The web app's Home Assistant picker lists (plan 6e, `GET /api/v1/ha/options`): from one cached `/api/states`
//! (every kind but notify) and one cached `/api/services` (notify), each kept 60 s by `AppState.clock` or fetched
//! again on `refresh=1` (unless fetched under 5 s ago), one fetch at a time. A cache belongs to the session it was
//! fetched under (the connection's generation), so a logout or another login never sees the old login's lists.

use crate::clock::Clock;
use crate::ha::client::{
    EntityStateJson, HaCallError, HaHandle, HaStatus, ServiceDomainJson, entity_domain,
};
use crate::ha::login::REQUEST_TIMEOUT;
use serde::Serialize;
use serde_json::Value;
use std::collections::HashSet;
use std::sync::{Arc, Mutex};

/// How long a fetched list is served from the cache.
pub const CACHE_MS: i64 = 60_000;
/// A `refresh=1` this soon after the last fetch is served from the cache (every fetch is a full `/api/states`
/// through the one connection task).
pub const REFRESH_MIN_MS: i64 = 5_000;
/// A failed fetch (or one that ran out of time) is the answer for this long, so requests against a slow or dead Home
/// Assistant share it instead of each queueing to try again.
pub const FAILURE_MS: i64 = 5_000;

/// What a picker lists (`kind=`).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum OptionKind {
    /// `media_player.*`
    MediaPlayer,
    /// `light.*`
    Light,
    /// `binary_sensor.*` of `device_class` occupancy, presence or motion.
    Presence,
    /// `script.*`, `scene.*`, `automation.*`, `button.*`, `input_button.*` (what a trigger button can run).
    Action,
    /// `notify.<service>`, from `/api/services`.
    Notify,
    /// `tts.*` (the speaker rest alarm's voice, `ha_settings.ha_rest_alarm_voice`; ruling R17).
    Tts,
}

impl OptionKind {
    pub fn parse(s: &str) -> Option<OptionKind> {
        Some(match s {
            "media_player" => OptionKind::MediaPlayer,
            "light" => OptionKind::Light,
            "presence" => OptionKind::Presence,
            "action" => OptionKind::Action,
            "notify" => OptionKind::Notify,
            "tts" => OptionKind::Tts,
            _ => return None,
        })
    }
}

/// One picker entry. `state` is the entity's state; `null` for a notify service (it has none).
#[derive(Debug, Clone, PartialEq, Eq, Serialize)]
pub struct OptionJson {
    pub entity_id: String,
    pub name: String,
    pub state: Option<String>,
}

const PRESENCE_CLASSES: [&str; 3] = ["occupancy", "presence", "motion"];
const ACTION_DOMAINS: [&str; 5] = ["script", "scene", "automation", "button", "input_button"];

/// The entities of `states` that `kind` lists (every kind but `Notify`, which comes from `/api/services`: see
/// `notify_options`), by name (case ignored), then entity id. An entity id that isn't `<domain>.<[a-z0-9_]+>` is
/// left out: an action or the watch would refuse it.
pub fn filter_options(states: &[EntityStateJson], kind: OptionKind) -> Vec<OptionJson> {
    let fits = |s: &EntityStateJson, domain: &str| match kind {
        OptionKind::MediaPlayer => domain == "media_player",
        OptionKind::Light => domain == "light",
        OptionKind::Presence => {
            domain == "binary_sensor"
                && s.attributes["device_class"]
                    .as_str()
                    .is_some_and(|c| PRESENCE_CLASSES.contains(&c))
        }
        OptionKind::Action => ACTION_DOMAINS.contains(&domain),
        OptionKind::Tts => domain == "tts",
        OptionKind::Notify => false,
    };
    let options = states
        .iter()
        .filter(|s| entity_domain(&s.entity_id).is_some_and(|d| fits(s, d)))
        .map(|s| OptionJson {
            entity_id: s.entity_id.clone(),
            name: match &s.attributes["friendly_name"] {
                Value::String(n) if !n.is_empty() => n.clone(),
                _ => s.entity_id.clone(),
            },
            state: Some(s.state.clone()),
        })
        .collect();
    sorted(options)
}

/// Each service of domain `notify` as `notify.<service>`, named by the service, state `null`. A service whose
/// `notify.<service>` isn't an entity id of that form is left out.
pub fn notify_options(services: &[ServiceDomainJson]) -> Vec<OptionJson> {
    let options = services
        .iter()
        .filter(|d| d.domain == "notify")
        .flat_map(|d| d.services.iter())
        .filter(|s| entity_domain(&format!("notify.{s}")).is_some())
        .map(|s| OptionJson {
            entity_id: format!("notify.{s}"),
            name: s.clone(),
            state: None,
        })
        .collect();
    sorted(options)
}

/// Each entity id once (the first), then by name, case ignored, then entity id.
fn sorted(options: Vec<OptionJson>) -> Vec<OptionJson> {
    let mut seen = HashSet::new();
    let mut options: Vec<OptionJson> = options
        .into_iter()
        .filter(|o| seen.insert(o.entity_id.clone()))
        .collect();
    options.sort_by(|a, b| {
        (a.name.to_lowercase(), &a.entity_id).cmp(&(b.name.to_lowercase(), &b.entity_id))
    });
    options
}

/// A fetched list, the session generation it was fetched under, and when (`AppState.clock`).
struct Cached<T> {
    generation: u64,
    fetched_at_ms: i64,
    list: Arc<Vec<T>>,
}

/// A failed fetch: the session generation it was under, when (`AppState.clock`), and why.
struct Failed {
    generation: u64,
    at_ms: i64,
    error: HaCallError,
}

/// One cached list, the last failure, and the lock that lets one request at a time fetch it.
struct Slot<T> {
    cached: Mutex<Option<Cached<T>>>,
    failed: Mutex<Option<Failed>>,
    fill: tokio::sync::Mutex<()>,
}

impl<T> Default for Slot<T> {
    fn default() -> Self {
        Slot {
            cached: Mutex::new(None),
            failed: Mutex::new(None),
            fill: tokio::sync::Mutex::new(()),
        }
    }
}

impl<T> Slot<T> {
    /// The cached list when it was fetched under `generation` less than `max_age_ms` ago.
    fn hit(&self, generation: u64, now_ms: i64, max_age_ms: i64) -> Option<(Arc<Vec<T>>, i64)> {
        let cached = lock(&self.cached);
        let c = cached.as_ref()?;
        (c.generation == generation && (0..max_age_ms).contains(&(now_ms - c.fetched_at_ms)))
            .then(|| (c.list.clone(), c.fetched_at_ms))
    }

    /// The last failure under `generation` when under `FAILURE_MS` old.
    fn failure(&self, generation: u64, now_ms: i64) -> Option<HaCallError> {
        let failed = lock(&self.failed);
        let f = failed.as_ref()?;
        (f.generation == generation && (0..FAILURE_MS).contains(&(now_ms - f.at_ms)))
            .then(|| f.error.clone())
    }

    fn fail(&self, generation: u64, now_ms: i64, error: HaCallError) -> HaCallError {
        *lock(&self.failed) = Some(Failed {
            generation,
            at_ms: now_ms,
            error: error.clone(),
        });
        error
    }

    /// The cached list while under 60 s old (5 s with `refresh`), else `fetch`'s, then cached. One fetch at a time:
    /// a request that waited for another's fetch takes its list, or its failure (kept `FAILURE_MS`). The whole of it,
    /// the wait for another's fetch included, ends within `REQUEST_TIMEOUT` (`Timeout`, which is then the failure).
    async fn get(
        &self,
        ha: &HaHandle,
        clock: &dyn Clock,
        refresh: bool,
        fetch: impl Future<Output = Result<Vec<T>, HaCallError>>,
    ) -> Result<(Arc<Vec<T>>, i64), HaCallError> {
        let generation = ha.generation();
        match tokio::time::timeout(
            REQUEST_TIMEOUT,
            self.get_within(generation, clock, refresh, fetch),
        )
        .await
        {
            Ok(answer) => answer,
            Err(_) => Err(self.fail(generation, clock.now_ms(), HaCallError::Timeout)),
        }
    }

    async fn get_within(
        &self,
        generation: u64,
        clock: &dyn Clock,
        refresh: bool,
        fetch: impl Future<Output = Result<Vec<T>, HaCallError>>,
    ) -> Result<(Arc<Vec<T>>, i64), HaCallError> {
        let max_age_ms = if refresh { REFRESH_MIN_MS } else { CACHE_MS };
        let known = || {
            let now_ms = clock.now_ms();
            match self.hit(generation, now_ms, max_age_ms) {
                Some(hit) => Some(Ok(hit)),
                None => self.failure(generation, now_ms).map(Err),
            }
        };
        if let Some(answer) = known() {
            return answer;
        }
        let _fill = self.fill.lock().await;
        if let Some(answer) = known() {
            return answer;
        }
        let list = match fetch.await {
            Ok(list) => Arc::new(list),
            Err(e) => return Err(self.fail(generation, clock.now_ms(), e)),
        };
        *lock(&self.failed) = None;
        let fetched_at_ms = clock.now_ms();
        *lock(&self.cached) = Some(Cached {
            generation,
            fetched_at_ms,
            list: list.clone(),
        });
        Ok((list, fetched_at_ms))
    }
}

/// The cached `/api/states` and `/api/services` (`HaState::options`).
#[derive(Default)]
pub struct OptionsCache {
    states: Slot<EntityStateJson>,
    services: Slot<ServiceDomainJson>,
}

/// `GET /api/v1/ha/options`' reply.
#[derive(Debug, Serialize)]
pub struct OptionsReply {
    pub options: Vec<OptionJson>,
    pub fetched_at_ms: i64,
}

impl OptionsCache {
    /// The options of `kind`, only while connected (logged out: `LoggedOut`; else `Unreachable`, even with a list
    /// cached): from the cache while it is fresh (under 60 s old, the same session; with `refresh`, under 5 s), else
    /// fetched through the connection task.
    pub async fn list(
        &self,
        ha: &HaHandle,
        clock: &dyn Clock,
        kind: OptionKind,
        refresh: bool,
    ) -> Result<OptionsReply, HaCallError> {
        match ha.status() {
            HaStatus::Connected => {}
            HaStatus::LoggedOut => return Err(HaCallError::LoggedOut),
            HaStatus::Connecting | HaStatus::Unreachable => return Err(HaCallError::Unreachable),
        }
        if kind == OptionKind::Notify {
            let (list, fetched_at_ms) = self
                .services
                .get(ha, clock, refresh, ha.fetch_services())
                .await?;
            return Ok(OptionsReply {
                options: notify_options(&list),
                fetched_at_ms,
            });
        }
        let (list, fetched_at_ms) = self
            .states
            .get(ha, clock, refresh, ha.fetch_states())
            .await?;
        Ok(OptionsReply {
            options: filter_options(&list, kind),
            fetched_at_ms,
        })
    }
}

fn lock<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}
