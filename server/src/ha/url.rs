//! What was typed → the Home Assistant URL, by the firmware's rules (`home_assistant/model/ha_url.h`).

const DEFAULT_PORT: &str = "8123";

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct HaUrlError;

impl std::fmt::Display for HaUrlError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str("not an http or https address")
    }
}

impl std::error::Error for HaUrlError {}

/// Trims spaces; a bare host gets `http://` and, without a port, `:8123`; the scheme must be http or https; a
/// trailing `/` is dropped. The result is then read by the HTTP client's own URL parser, so both see the same host:
/// a login in it (`user:pass@host`, an empty one too), an empty port, no host, a query, a fragment or a backslash is refused (a login would travel in
/// every request and could reach a log line).
pub fn normalize_ha_url(input: &str) -> Result<String, HaUrlError> {
    let text = input.trim_matches([' ', '\t', '\r', '\n']);
    if text.contains('\\') {
        return Err(HaUrlError);
    }
    let url = match text.split_once("://") {
        Some((scheme, rest)) => {
            let rest = rest.trim_end_matches('/');
            if !matches!(scheme, "http" | "https") || rest.is_empty() {
                return Err(HaUrlError);
            }
            format!("{scheme}://{rest}")
        }
        None => {
            let text = text.trim_end_matches('/');
            if text.is_empty() {
                return Err(HaUrlError);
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
        return Err(HaUrlError);
    }
    let parsed = reqwest::Url::parse(&url).map_err(|_| HaUrlError)?;
    let plain = parsed.username().is_empty()
        && parsed.password().is_none()
        && parsed.host_str().is_some_and(|h| !h.is_empty())
        && parsed.query().is_none()
        && parsed.fragment().is_none();
    if plain { Ok(url) } else { Err(HaUrlError) }
}
