//! The server's own Home Assistant login, for the web app only (GLOSSARY "Web Home Assistant login"; plan 6e).

pub mod secret;
pub mod session_file;
pub mod url;

use secret::Secret;
use session_file::HaSessionFile;
use url::normalize_ha_url;

/// The login from the server's settings (`WORKOUTD_HA_URL`, `_USERNAME`, `_PASSWORD`), as typed: a bad URL is
/// reported by the login, it does not stop the server.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct HaEnvLogin {
    pub url: String,
    pub username: String,
    pub password: Secret,
}

/// What the server does about Home Assistant when it starts.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum StartupChoice {
    UseFile,
    LoginWithEnv,
    Nothing,
}

/// The session file is used unless the env login names another Home Assistant or user.
pub fn startup_choice(file: Option<&HaSessionFile>, env: Option<&HaEnvLogin>) -> StartupChoice {
    match (file, env) {
        (Some(f), Some(e))
            if f.username == e.username
                && normalize_ha_url(&e.url).is_ok_and(|url| url == f.url) =>
        {
            StartupChoice::UseFile
        }
        (_, Some(_)) => StartupChoice::LoginWithEnv,
        (Some(_), None) => StartupChoice::UseFile,
        (None, None) => StartupChoice::Nothing,
    }
}
