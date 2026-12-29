//! What was typed → the Home Assistant URL, by the firmware's rules (`home_assistant/model/ha_url.h`).

use crate::slices::home_assistant::address::{AddressPolicy, literal_ip};

const DEFAULT_PORT: &str = "8123";

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum HaUrlError {
    /// Not an http or https address, or one with a login, a query, a fragment ...
    NotHttp,
    /// The host is a literal address Home Assistant can't be at (`address.rs`).
    NotAllowed,
}

impl std::fmt::Display for HaUrlError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str(match self {
            HaUrlError::NotHttp => "not an http or https address",
            HaUrlError::NotAllowed => "address not allowed",
        })
    }
}

impl std::error::Error for HaUrlError {}

/// Trims spaces; a bare host gets `http://` and, without a port, `:8123`; the scheme must be http or https; a
/// trailing `/` is dropped. The result is then read by the HTTP client's own URL parser, so both see the same host:
/// a login in it (`user:pass@host`, an empty one too), an empty port, no host, a query, a fragment or a backslash is refused (a login would travel in
/// every request and could reach a log line).
///
/// A host that is a literal address must be one `addresses` allows (never loopback, link-local, unspecified, multicast
/// or broadcast in production): else `NotAllowed`. A name is checked when it is resolved (`address::CheckedResolver`).
pub fn normalize_ha_url_for(input: &str, addresses: AddressPolicy) -> Result<String, HaUrlError> {
    let (url, parsed) = normalize(input)?;
    match literal_ip(&parsed) {
        Some(ip) if !addresses.allows(ip) => Err(HaUrlError::NotAllowed),
        _ => Ok(url),
    }
}

/// `normalize_ha_url_for` with production's addresses.
pub fn normalize_ha_url(input: &str) -> Result<String, HaUrlError> {
    normalize_ha_url_for(input, AddressPolicy::default())
}

/// The rules above without the address check: for comparing two URLs (`startup_choice`).
pub(crate) fn normalize_syntax(input: &str) -> Result<String, HaUrlError> {
    normalize(input).map(|(url, _)| url)
}

fn normalize(input: &str) -> Result<(String, reqwest::Url), HaUrlError> {
    let text = input.trim_matches([' ', '\t', '\r', '\n']);
    if text.contains('\\') {
        return Err(HaUrlError::NotHttp);
    }
    let url = match text.split_once("://") {
        Some((scheme, rest)) => {
            let rest = rest.trim_end_matches('/');
            if !matches!(scheme, "http" | "https") || rest.is_empty() {
                return Err(HaUrlError::NotHttp);
            }
            format!("{scheme}://{rest}")
        }
        None => {
            let text = text.trim_end_matches('/');
            if text.is_empty() {
                return Err(HaUrlError::NotHttp);
            }
            let (host, path) = text.split_at(text.find('/').unwrap_or(text.len()));
            if host.contains(':') {
                format!("http://{text}")
            } else {
                format!("http://{host}:{DEFAULT_PORT}{path}")
            }
        }
    };
    // An `@` in the authority is a login, even an empty one (`http://@h`, `http://:@h`); an empty port (`http://h:`)
    // is a typo the parser would quietly drop.
    let authority = url.split_once("://").map_or("", |(_, rest)| {
        rest.split(['/', '?', '#']).next().unwrap_or("")
    });
    if authority.contains('@') || authority.ends_with(':') {
        return Err(HaUrlError::NotHttp);
    }
    let parsed = reqwest::Url::parse(&url).map_err(|_| HaUrlError::NotHttp)?;
    let plain = parsed.username().is_empty()
        && parsed.password().is_none()
        && parsed.host_str().is_some_and(|h| !h.is_empty())
        && parsed.query().is_none()
        && parsed.fragment().is_none();
    if plain {
        Ok((url, parsed))
    } else {
        Err(HaUrlError::NotHttp)
    }
}
