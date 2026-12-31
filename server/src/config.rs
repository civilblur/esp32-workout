//! Runtime settings from the environment (R33).

use crate::slices::home_assistant::HaEnvLogin;
use crate::slices::home_assistant::secret::Secret;
use std::net::SocketAddr;
use std::path::PathBuf;

const DEFAULT_DATA_DIR: &str = "/data";
const DEFAULT_LISTEN: &str = "0.0.0.0:8787";

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Config {
    pub data_dir: PathBuf,
    pub listen: SocketAddr,
    /// The Home Assistant login from the server's settings, when all three are set.
    pub ha_login: Option<HaEnvLogin>,
    /// The startup log line when one or two of the three are set (so the login is ignored): the missing ones by name
    /// only, never a value, and without the words the owner greps the logs for (R31): `WORKOUTD_HA_PASSWORD` is
    /// "secret".
    pub ha_login_incomplete: Option<String>,
    /// `WORKOUTD_PUBLIC_URL`: this server's address on the network, as the device has it (`http://192.168.8.178:8787`),
    /// where Home Assistant's media player fetches the rest alarm sound for the web's SEND TEST. `None`: unset, or not
    /// such an address (`public_url_refused` says why, for the startup log).
    pub public_url: Option<String>,
    pub public_url_refused: Option<String>,
}

impl Config {
    /// `WORKOUT_DATA_DIR` and `WORKOUT_LISTEN`; an unset or empty one takes its default. `WORKOUTD_HA_URL`,
    /// `WORKOUTD_HA_USERNAME` and `WORKOUTD_HA_PASSWORD` count only all together.
    pub fn from_vars(get: impl Fn(&str) -> Option<String>) -> Result<Config, String> {
        let set = |name: &str| get(name).filter(|v| !v.is_empty());
        let var = |name: &str, default: &str| set(name).unwrap_or_else(|| default.to_string());
        let ha_vars = [
            ("WORKOUTD_HA_URL", "url"),
            ("WORKOUTD_HA_USERNAME", "username"),
            ("WORKOUTD_HA_PASSWORD", "secret"),
        ];
        let missing: Vec<&str> = ha_vars
            .iter()
            .filter(|(name, _)| set(name).is_none())
            .map(|&(_, word)| word)
            .collect();
        let ha_login_incomplete =
            (!missing.is_empty() && missing.len() < ha_vars.len()).then(|| {
                format!(
                    "env login incomplete; ignored (missing: {})",
                    missing.join(", ")
                )
            });
        let ha_login = || {
            Some(HaEnvLogin {
                url: set("WORKOUTD_HA_URL")?,
                username: set("WORKOUTD_HA_USERNAME")?,
                password: Secret::from(set("WORKOUTD_HA_PASSWORD")?),
            })
        };
        let (public_url, public_url_refused) =
            match set("WORKOUTD_PUBLIC_URL").map(|v| parse_public_url(&v)) {
                None => (None, None),
                Some(Ok(url)) => (Some(url), None),
                Some(Err(why)) => (None, Some(format!("WORKOUTD_PUBLIC_URL ignored: {why}"))),
            };
        let listen = var("WORKOUT_LISTEN", DEFAULT_LISTEN);
        Ok(Config {
            data_dir: PathBuf::from(var("WORKOUT_DATA_DIR", DEFAULT_DATA_DIR)),
            listen: listen
                .parse()
                .map_err(|_| format!("WORKOUT_LISTEN is not an address:port: {listen}"))?,
            ha_login: ha_login(),
            ha_login_incomplete,
            public_url,
            public_url_refused,
        })
    }

    pub fn from_env() -> Result<Config, String> {
        Config::from_vars(|name| std::env::var(name).ok())
    }

    pub fn db_path(&self) -> PathBuf {
        self.data_dir.join("workout.db")
    }

    pub fn backup_dir(&self) -> PathBuf {
        self.data_dir.join("backup")
    }

    /// The change log's folder (spec "The change log").
    pub fn changes_dir(&self) -> PathBuf {
        self.data_dir.join("changes")
    }
}

/// `WORKOUTD_PUBLIC_URL` as `scheme://host[:port]`: http or https, a host a media player on the network can fetch
/// from (not loopback, not unspecified, IPv4-mapped ones included, nothing in IPv6's `::/96`; not `localhost`, with or
/// without a trailing `.`), nothing after it but one `/`.
pub fn parse_public_url(text: &str) -> Result<String, String> {
    use std::net::IpAddr;
    let url = reqwest::Url::parse(text.trim()).map_err(|_| "not a URL".to_string())?;
    if !matches!(url.scheme(), "http" | "https") {
        return Err("not http or https".into());
    }
    if !url.username().is_empty() || url.password().is_some() {
        return Err("has a login in it".into());
    }
    if !matches!(url.path(), "" | "/") || url.query().is_some() || url.fragment().is_some() {
        return Err("has more than scheme, host and port".into());
    }
    let host = url.host_str().ok_or("has no host")?;
    let bare = host.trim_start_matches('[').trim_end_matches(']');
    match bare.parse::<IpAddr>() {
        Ok(ip) => {
            // `::/96` (the old IPv4-compatible `::a.b.c.d`, `::` and `::1` among them): no address to fetch from.
            let compatible =
                matches!(ip, IpAddr::V6(v6) if v6.segments()[..6].iter().all(|s| *s == 0));
            let ip = ip.to_canonical();
            if compatible || ip.is_loopback() || ip.is_unspecified() {
                return Err(
                    "a media player can't fetch from a loopback or unspecified address".into(),
                );
            }
        }
        Err(_) => {
            let name = bare.strip_suffix('.').unwrap_or(bare).to_ascii_lowercase();
            if name == "localhost" || name.ends_with(".localhost") {
                return Err("a media player can't fetch from localhost".into());
            }
        }
    }
    Ok(match url.port() {
        Some(port) => format!("{}://{host}:{port}", url.scheme()),
        None => format!("{}://{host}", url.scheme()),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn public_url_is_a_network_address() {
        for (typed, want) in [
            ("http://192.168.8.178:8787", "http://192.168.8.178:8787"),
            ("http://192.168.8.178:8787/", "http://192.168.8.178:8787"),
            (" https://workout.lan ", "https://workout.lan"),
            ("http://[fd00::5]:8787", "http://[fd00::5]:8787"),
            ("http://Workout.LAN:8787", "http://workout.lan:8787"),
        ] {
            assert_eq!(parse_public_url(typed).as_deref(), Ok(want), "{typed}");
        }
        for typed in [
            "192.168.8.178:8787",
            "ftp://192.168.8.178",
            "http://localhost:8787",
            "http://app.localhost",
            "http://127.0.0.1:8787",
            "http://127.1.2.3",
            "http://0x7f.1",
            "http://[::1]:8787",
            "http://[::ffff:127.0.0.1]:8787",
            "http://0.0.0.0:8787",
            "http://[::]:8787",
            "http://[::127.0.0.1]:8787",
            "http://[::7f00:1]",
            "http://[::c0a8:8b2]:8787",
            "http://localhost.:8787",
            "http://app.localhost.",
            "http://user:pw@192.168.8.178",
            "http://192.168.8.178/x",
            "http://192.168.8.178/?a=1",
            "http://192.168.8.178/#x",
            "not a url",
        ] {
            assert!(parse_public_url(typed).is_err(), "{typed}");
        }
    }

    #[test]
    fn a_refused_public_url_is_ignored_with_a_line() {
        let config = Config::from_vars(|name| {
            (name == "WORKOUTD_PUBLIC_URL").then(|| "http://localhost:8787".to_string())
        })
        .unwrap();
        assert_eq!(config.public_url, None);
        assert!(
            config
                .public_url_refused
                .unwrap()
                .starts_with("WORKOUTD_PUBLIC_URL ignored")
        );
        let config = Config::from_vars(|name| {
            (name == "WORKOUTD_PUBLIC_URL").then(|| "http://192.168.8.178:8787".to_string())
        })
        .unwrap();
        assert_eq!(
            config.public_url.as_deref(),
            Some("http://192.168.8.178:8787")
        );
        assert_eq!(config.public_url_refused, None);
    }
}
