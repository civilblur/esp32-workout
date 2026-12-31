//! The server slices (GLOSSARY "Server slice"): each owns its tables and is their only writer, through its entry
//! points. `Slices` builds every slice once and holds their handles; the adapters reach the data only through them.

pub mod accounts;
pub mod db;
pub mod devices;
pub mod home_assistant;
pub mod live_session;
pub mod mcp_access;
pub mod pictures;
pub mod records;
pub mod restore;
pub mod sounds;
pub mod stats;
pub mod streams;
pub mod training;

use crate::clock::Clock;
use accounts::Accounts;
use db::{Store, StoreError};
use devices::Devices;
use home_assistant::{HaEnvLogin, HaState};
use live_session::LiveSession;
use mcp_access::McpAccess;
use pictures::Pictures;
use records::Records;
use stats::Stats;
use std::path::PathBuf;
use std::sync::Arc;
use streams::Streams;
use training::Training;

/// What Home Assistant's slice starts with (`main` reads it from the environment; tests leave it empty).
#[derive(Default)]
pub struct HaConfig {
    pub data_dir: Option<PathBuf>,
    pub env_login: Option<HaEnvLogin>,
    pub public_url: Option<String>,
}

/// Every slice's handle.
#[derive(Clone)]
pub struct Slices {
    pub db: Arc<Store>,
    pub records: Arc<Records>,
    pub stats: Arc<Stats>,
    pub accounts: Arc<Accounts>,
    pub devices: Arc<Devices>,
    pub pictures: Arc<Pictures>,
    pub ha: Arc<HaState>,
    pub streams: Arc<Streams>,
    pub mcp_access: Arc<McpAccess>,
    pub training: Arc<Training>,
    pub live_session: Arc<LiveSession>,
}

impl Slices {
    /// `setup_token_env`: `WORKOUTD_SETUP_TOKEN`.
    pub fn new(
        store: Store,
        clock: Arc<dyn Clock>,
        ha: HaConfig,
        setup_token_env: Option<String>,
    ) -> Result<Slices, StoreError> {
        let db = Arc::new(store);
        let records = Arc::new(Records::new(db.clone(), clock.clone())?);
        let streams = Arc::new(Streams::new(db.clone(), clock.clone()));
        let accounts = Arc::new(Accounts::new(
            db.clone(),
            clock.clone(),
            streams.clone(),
            setup_token_env,
        )?);
        let devices = Arc::new(Devices::new(db.clone(), clock.clone(), streams.clone()));
        let pictures = Arc::new(Pictures::new(db.clone(), clock.clone()));
        let mcp_access = Arc::new(McpAccess::new(db.clone(), clock.clone()));
        let training = Arc::new(Training::new(records.clone(), clock.clone()));
        let live_session = LiveSession::new(records.clone(), clock.clone());
        let stats = Arc::new(Stats::new(records.clone(), clock));
        let ha = Arc::new(
            HaState::new(db.clone(), ha.data_dir, ha.env_login).with_public_url(ha.public_url),
        );
        Ok(Slices {
            db,
            records,
            stats,
            accounts,
            devices,
            pictures,
            ha,
            streams,
            mcp_access,
            training,
            live_session,
        })
    }
}
