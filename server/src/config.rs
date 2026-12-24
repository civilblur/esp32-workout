//! Runtime settings from the environment (R33).

use std::net::SocketAddr;
use std::path::PathBuf;

const DEFAULT_DATA_DIR: &str = "/data";
const DEFAULT_LISTEN: &str = "0.0.0.0:8787";

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Config {
    pub data_dir: PathBuf,
    pub listen: SocketAddr,
}

impl Config {
    /// `WORKOUT_DATA_DIR` and `WORKOUT_LISTEN`; an unset or empty one takes its default.
    pub fn from_vars(get: impl Fn(&str) -> Option<String>) -> Result<Config, String> {
        let var = |name: &str, default: &str| {
            get(name)
                .filter(|v| !v.is_empty())
                .unwrap_or_else(|| default.to_string())
        };
        let listen = var("WORKOUT_LISTEN", DEFAULT_LISTEN);
        Ok(Config {
            data_dir: PathBuf::from(var("WORKOUT_DATA_DIR", DEFAULT_DATA_DIR)),
            listen: listen
                .parse()
                .map_err(|_| format!("WORKOUT_LISTEN is not an address:port: {listen}"))?,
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
}
