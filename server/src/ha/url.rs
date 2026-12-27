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
/// trailing `/` is dropped. A login in the address (`user:pass@host`) is refused: it would travel in every request
/// and could reach a log line.
pub fn normalize_ha_url(input: &str) -> Result<String, HaUrlError> {
    let text = input.trim_matches([' ', '\t', '\r', '\n']);
    let authority = text.split_once("://").map_or(text, |(_, rest)| rest);
    let authority = &authority[..authority.find(['/', '?', '#']).unwrap_or(authority.len())];
    if authority.contains('@') {
        return Err(HaUrlError);
    }
    match text.split_once("://") {
        Some((scheme, rest)) => {
            let rest = rest.trim_end_matches('/');
            if !matches!(scheme, "http" | "https") || rest.is_empty() {
                return Err(HaUrlError);
            }
            Ok(format!("{scheme}://{rest}"))
        }
        None => {
            let text = text.trim_end_matches('/');
            if text.is_empty() {
                return Err(HaUrlError);
            }
            let (host, path) = text.split_at(text.find('/').unwrap_or(text.len()));
            if host.contains(':') {
                Ok(format!("http://{text}"))
            } else {
                Ok(format!("http://{host}:{DEFAULT_PORT}{path}"))
            }
        }
    }
}
