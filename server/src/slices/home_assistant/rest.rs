//! The REST side of the connection (plan 6e): service calls, `GET /api/states` and `GET /api/services` with the
//! bearer token, only ever to the session's own Home Assistant URL. The connection task (`client.rs`) owns the rule
//! "a 401: one refresh, then one retry"; this file builds the requests, reads the replies and maps the errors to
//! `HaCallError`, which never carries a reply body.

use crate::slices::home_assistant::client::{HaCallError, ServiceCall};
use crate::slices::home_assistant::log;
use crate::slices::home_assistant::session_file::HaSessionFile;
use serde::de::DeserializeOwned;
use serde_json::{Map, Value};

/// `/api/states` of a large Home Assistant is a few MB; a bigger reply (of it or of `/api/services`) is refused
/// (`Refused`, "reply too large").
pub const MAX_STATES_BYTES: usize = 16 << 20;

/// The path and body of `call`: `/api/services/<domain>/<service>` with `{"entity_id", ...data}`. Refused before it
/// is sent (`status` 0) when the domain or service isn't a Home Assistant name or `data` isn't an object.
pub fn service_request(call: &ServiceCall) -> Result<(String, Value), HaCallError> {
    if !is_name(&call.domain) || !is_name(&call.service) {
        log::line("service call refused: not a service name");
        return Err(HaCallError::Refused {
            status: 0,
            reason: "not a service name".into(),
        });
    }
    // Never an empty target: what Home Assistant does with one is not to be relied on (code review 2026-12-29).
    if call.entity_id.0.is_empty() {
        log::line("service call refused: no entity");
        return Err(HaCallError::Refused {
            status: 0,
            reason: "no entity".into(),
        });
    }
    let mut body = Map::new();
    body.insert("entity_id".into(), call.entity_id.to_json());
    match &call.data {
        Value::Object(data) => {
            for (k, v) in data.iter().filter(|(k, _)| *k != "entity_id") {
                body.insert(k.clone(), v.clone());
            }
        }
        Value::Null => {}
        _ => {
            return Err(HaCallError::Refused {
                status: 0,
                reason: "data is not an object".into(),
            });
        }
    }
    Ok((
        format!("/api/services/{}/{}", call.domain, call.service),
        Value::Object(body),
    ))
}

/// One request built on the session's URL, with its bearer token.
pub async fn send(
    client: &reqwest::Client,
    session: &HaSessionFile,
    build: impl Fn(&reqwest::Client, &str) -> reqwest::RequestBuilder,
) -> Result<reqwest::Response, HaCallError> {
    build(client, &session.url)
        .bearer_auth(session.access_token.expose())
        .send()
        .await
        .map_err(call_error)
}

/// A service call's answer: any 2xx is done (the body, the changed states, isn't used).
pub fn call_answer(reply: &reqwest::Response) -> Result<(), HaCallError> {
    if reply.status().is_success() {
        Ok(())
    } else {
        Err(refused(reply.status()))
    }
}

/// The JSON list `GET /api/states` or `GET /api/services` answers, read up to `MAX_STATES_BYTES`.
pub async fn read_list<T: DeserializeOwned>(
    reply: reqwest::Response,
) -> Result<Vec<T>, HaCallError> {
    let status = reply.status();
    if !status.is_success() {
        return Err(refused(status));
    }
    let refusal = |reason: &str| HaCallError::Refused {
        status: status.as_u16(),
        reason: reason.into(),
    };
    let bytes = read_capped(reply, MAX_STATES_BYTES)
        .await
        .map_err(|e| match e {
            Capped::TooLarge => {
                log::line("reply not read: too large");
                refusal("reply too large")
            }
            Capped::Failed(e) => match call_error(e) {
                HaCallError::Timeout => HaCallError::Timeout,
                _ => refusal("not a Home Assistant reply"),
            },
        })?;
    serde_json::from_slice(&bytes).map_err(|_| refusal("not a Home Assistant reply"))
}

/// Why a capped read stopped.
pub enum Capped {
    TooLarge,
    Failed(reqwest::Error),
}

/// Reads a reply body chunk by chunk, stopping as soon as it would pass `cap` bytes.
pub async fn read_capped(mut reply: reqwest::Response, cap: usize) -> Result<Vec<u8>, Capped> {
    let mut out = Vec::new();
    while let Some(chunk) = reply.chunk().await.map_err(Capped::Failed)? {
        if out.len() + chunk.len() > cap {
            return Err(Capped::TooLarge);
        }
        out.extend_from_slice(&chunk);
    }
    Ok(out)
}

/// A Home Assistant domain or service name: `[a-z0-9_]+`.
pub fn is_name(s: &str) -> bool {
    !s.is_empty()
        && s.bytes()
            .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'_')
}

/// A non-2xx status: 502–504 (a proxy in front of a Home Assistant that is down) is unreachable; any other is
/// Home Assistant's refusal, with the status' own name as the reason.
fn refused(status: reqwest::StatusCode) -> HaCallError {
    log::line(&format!("request refused: HTTP {}", status.as_u16()));
    match status.as_u16() {
        502..=504 => HaCallError::Unreachable,
        s => HaCallError::Refused {
            status: s,
            reason: status
                .canonical_reason()
                .map_or_else(|| format!("HTTP {s}"), String::from),
        },
    }
}

/// A request that got no answer: `Timeout` after 10 s, else `Unreachable`; a name that resolves to a refused address
/// is refused before it is sent (`status` 0). Logged as a kind only (no URL, no address).
fn call_error(e: reqwest::Error) -> HaCallError {
    let e = e.without_url();
    if crate::slices::home_assistant::address::is_not_allowed(&e) {
        log::line("request refused: address not allowed");
        return HaCallError::Refused {
            status: 0,
            reason: "address not allowed".into(),
        };
    }
    if e.is_timeout() {
        log::line("request failed: timed out");
        return HaCallError::Timeout;
    }
    let kind = if e.is_connect() {
        "can't connect"
    } else {
        "no reply"
    };
    log::line(&format!("request failed: {kind}"));
    HaCallError::Unreachable
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::slices::home_assistant::client::EntityIds;
    use serde_json::json;

    fn stop(ids: Vec<String>) -> ServiceCall {
        ServiceCall {
            domain: "media_player".into(),
            service: "media_stop".into(),
            entity_id: EntityIds(ids),
            data: Value::Null,
        }
    }

    /// Code review 2026-12-29: an empty target is refused before it is sent; one is a string, several a list.
    #[test]
    fn a_service_request_names_its_entities_and_never_none() {
        assert_eq!(
            service_request(&stop(vec![])),
            Err(HaCallError::Refused {
                status: 0,
                reason: "no entity".into()
            })
        );
        let (path, body) = service_request(&stop(vec!["media_player.a".into()])).unwrap();
        assert_eq!(path, "/api/services/media_player/media_stop");
        assert_eq!(body, json!({"entity_id": "media_player.a"}));
        let (_, body) = service_request(&stop(vec![
            "media_player.a".into(),
            "media_player.b".into(),
        ]))
        .unwrap();
        assert_eq!(
            body,
            json!({"entity_id": ["media_player.a", "media_player.b"]})
        );
    }
}
