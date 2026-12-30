use std::error::Error;
use std::path::Path;
use std::sync::Arc;
use std::time::Duration;
use tokio::signal::unix::{SignalKind, signal};
use workoutd::api::{AppState, router};
use workoutd::clock::{Clock, SystemClock};
use workoutd::config::Config;
use workoutd::day::Day;
use workoutd::slices::db::StoreError;
use workoutd::slices::db::backup::{
    Backup, backup_if_changed, private_files, private_or_safe_dir, prune,
};
use workoutd::slices::db::change_log;
use workoutd::slices::db::{LockError, ServerLock, Store, downgrade};
use workoutd::slices::{HaConfig, Slices};

const BACKUP_EVERY: Duration = Duration::from_secs(24 * 60 * 60);
const BACKUPS_KEPT: usize = 7;

#[cfg(target_os = "macos")]
type Mode = u16;
#[cfg(not(target_os = "macos"))]
type Mode = u32;

unsafe extern "C" {
    /// POSIX `umask(2)`; declared here because std has no call for it. It only sets a process value and cannot fail.
    safe fn umask(mask: Mode) -> Mode;
}

#[tokio::main]
async fn main() -> Result<(), Box<dyn Error>> {
    // Every file the server makes (database, journal, backups) is for its own user only.
    umask(0o077);
    let config = Config::from_env()?;
    // `workoutd --downgrade-to 2` on the stopped server: the way back to an older server without losing a set
    // (server/README.md "Restore"). It does that and exits, serving nothing.
    if let Some(to) = downgrade_arg(std::env::args().skip(1))? {
        let path = config.db_path();
        let lock = match ServerLock::take(&config.data_dir) {
            Ok(lock) => lock,
            Err(e) => {
                eprintln!("downgrade of {} refused: {e}", path.display());
                std::process::exit(1);
            }
        };
        match downgrade(&path, to, &lock) {
            Ok(()) => {
                println!("database {} is now version {to}", path.display());
                std::process::exit(0);
            }
            Err(e) => {
                eprintln!("downgrade of {} refused: {e}", path.display());
                std::process::exit(1);
            }
        }
    }
    if let Some(line) = &config.ha_login_incomplete {
        workoutd::slices::home_assistant::log::line(line);
    }
    if let Some(line) = &config.public_url_refused {
        eprintln!("{line}");
    }
    private_or_safe_dir(&config.data_dir)?;
    // Held until `main` returns: a restore or a downgrade refuses while the server runs.
    let _lock = match ServerLock::take(&config.data_dir) {
        Ok(lock) => lock,
        Err(LockError::Running) => {
            return Err("another workoutd holds the server lock on this data folder".into());
        }
        Err(e) => return Err(e.into()),
    };
    private_files(
        &config.db_path(),
        &config.backup_dir(),
        &config.changes_dir(),
    )?;
    let clock = Arc::new(SystemClock);
    let today = Day::from_ms_utc(clock.now_ms()).to_string();
    let store = Store::open_for_server(
        &config.db_path(),
        &config.backup_dir(),
        &config.changes_dir(),
        &today,
    )?;

    let ha = HaConfig {
        data_dir: Some(config.data_dir.clone()),
        env_login: config.ha_login.clone(),
        public_url: config.public_url.clone(),
    };
    let setup_token = std::env::var("WORKOUTD_SETUP_TOKEN").ok();
    let slices = Slices::new(store, clock.clone(), ha, setup_token)?;
    let state = AppState::from_slices(slices, clock);
    state.slices.records.apply_seed()?;
    if let Some(t) = state.slices.accounts.setup_token_to_print() {
        // The one secret ever logged: the owner reads it from `docker logs` to create the first account.
        eprintln!("setup token: {t}");
    }

    // Both handlers are in place before the first request, so a stop right after start is still graceful. As PID 1 in
    // the container, SIGTERM would otherwise be ignored.
    let mut terminate = signal(SignalKind::terminate())?;
    let mut interrupt = signal(SignalKind::interrupt())?;
    // The rest alarm sounds, drawn once now (about 2.6 MB each): no request draws one.
    workoutd::slices::sounds::prepare();
    let listener = tokio::net::TcpListener::bind(config.listen).await?;
    eprintln!(
        "workoutd {} listening on {}, data {}",
        env!("CARGO_PKG_VERSION"),
        config.listen,
        config.data_dir.display()
    );
    tokio::spawn(backup_daily(state.clone(), config.clone()));
    // The Home Assistant connection task: connects now when there is a session file, and after every login. Only the
    // web app uses it; the device never goes through the server for Home Assistant.
    state.start_ha();
    // The env login (when set, no web login saved and no session file of that Home Assistant and user): in the
    // background, so a Home Assistant that starts after the server is waited for.
    let (ha, ha_clock) = (state.slices.ha.clone(), state.clock.clone());
    tokio::spawn(async move { ha.env_login_at_start(&*ha_clock).await });
    axum::serve(listener, router(state))
        .with_graceful_shutdown(async move {
            tokio::select! {
                _ = terminate.recv() => {}
                _ = interrupt.recv() => {}
            }
        })
        .await?;
    Ok(())
}

/// The target of `--downgrade-to <n>`, if given; any other argument is refused.
fn downgrade_arg(mut args: impl Iterator<Item = String>) -> Result<Option<i64>, String> {
    match args.next().as_deref() {
        None => Ok(None),
        Some("--downgrade-to") => {
            let to = args
                .next()
                .and_then(|n| n.parse().ok())
                .ok_or("--downgrade-to needs a version number")?;
            match args.next() {
                None => Ok(Some(to)),
                Some(extra) => Err(format!("unknown argument {extra}")),
            }
        }
        Some(other) => Err(format!(
            "unknown argument {other} (only --downgrade-to <n>)"
        )),
    }
}

/// One backup now and one every 24 h, each only when something changed since the newest. A failure is logged and the server keeps running.
async fn backup_daily(state: AppState, config: Config) {
    let mut ticks = tokio::time::interval(BACKUP_EVERY);
    ticks.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
    loop {
        ticks.tick().await;
        let (store, dir, changes) = (
            state.slices.db.clone(),
            config.backup_dir(),
            config.changes_dir(),
        );
        let day = Day::from_ms_utc(state.clock.now_ms()).to_string();
        let done = tokio::task::spawn_blocking(move || backup(&store, &dir, &changes, &day)).await;
        match done {
            Ok(Ok(())) => {}
            Ok(Err(e)) => eprintln!("backup failed: {e}"),
            Err(e) => eprintln!("backup failed: {e}"),
        }
    }
}

fn backup(store: &Store, dir: &Path, changes: &Path, day: &str) -> Result<(), StoreError> {
    match backup_if_changed(store, dir, day)? {
        Backup::Written(path) => eprintln!("backup written: {}", path.display()),
        Backup::Skipped { newest } => eprintln!("backup skipped: nothing changed since {newest}"),
        Backup::Kept { today } => {
            eprintln!("backup skipped: {today} is kept; later changes are in the change log")
        }
    }
    prune(dir, BACKUPS_KEPT).map_err(StoreError::Io)?;
    if let Some(log_id) = store.log_id() {
        let removed = change_log::prune(changes, dir, &log_id, day).map_err(StoreError::Io)?;
        if removed > 0 {
            eprintln!("change log: {removed} old file(s) removed");
        }
    }
    Ok(())
}
