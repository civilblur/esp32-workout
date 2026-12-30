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
use workoutd::slices::db::change_log::Coverage;
use workoutd::slices::db::files::SafetyCopy;
use workoutd::slices::db::{LockError, ServerLock, Store, downgrade};
use workoutd::slices::restore::{self, Mode as RestoreMode, RestoreError, RestoreRequest};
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
    let command = match parse_args(std::env::args().skip(1).collect()) {
        Ok(c) => c,
        Err(e) => {
            eprintln!("{e}");
            std::process::exit(1);
        }
    };
    let offset = std::env::var("WORKOUTD_LOCAL_OFFSET").ok();
    match command {
        Command::Serve | Command::Downgrade(_) => {}
        Command::ListBackups => std::process::exit(list_backups(&config, offset.as_deref())),
        Command::RemoveCopy(name) => std::process::exit(remove_copy(&config, &name)),
        Command::Restore {
            copy,
            mode,
            accept_partial,
        } => std::process::exit(run_restore(
            &config,
            copy,
            mode,
            accept_partial,
            offset.as_deref(),
        )),
    }
    // `workoutd --downgrade-to 2` on the stopped server: the way back to an older server without losing a set
    // (server/README.md "Restore"). It does that and exits, serving nothing.
    if let Command::Downgrade(to) = command {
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

/// What `workoutd` was asked to do.
#[derive(Debug, PartialEq, Eq)]
enum Command {
    Serve,
    Downgrade(i64),
    ListBackups,
    RemoveCopy(String),
    Restore {
        copy: String,
        mode: RestoreMode,
        accept_partial: bool,
    },
}

const USAGE: &str = "usage: workoutd [--restore <copy> [--no-replay] [--accept-partial] | --list-backups | \
                     --remove-copy <name> | --downgrade-to <n>]";

/// The command line; anything else is refused with the usage line.
fn parse_args(args: Vec<String>) -> Result<Command, String> {
    let bad = |why: &str| format!("{why}\n{USAGE}");
    let mut it = args.into_iter();
    let Some(first) = it.next() else {
        return Ok(Command::Serve);
    };
    let rest: Vec<String> = it.collect();
    let cmd = match first.as_str() {
        "--downgrade-to" => match rest.as_slice() {
            [n] => Command::Downgrade(
                n.parse()
                    .map_err(|_| bad("--downgrade-to needs a version number"))?,
            ),
            _ => return Err(bad("--downgrade-to needs a version number")),
        },
        "--list-backups" if rest.is_empty() => Command::ListBackups,
        "--remove-copy" => match rest.as_slice() {
            [name] => Command::RemoveCopy(name.clone()),
            _ => return Err(bad("--remove-copy needs the name of a copy")),
        },
        "--restore" => {
            let Some((copy, flags)) = rest.split_first() else {
                return Err(bad("--restore needs the name of a copy"));
            };
            if copy.starts_with("--") {
                return Err(bad("--restore needs the name of a copy"));
            }
            let (mut mode, mut accept_partial) = (RestoreMode::Default, false);
            for f in flags {
                match f.as_str() {
                    "--no-replay" => mode = RestoreMode::NoReplay,
                    "--accept-partial" => accept_partial = true,
                    other => return Err(bad(&format!("unknown argument {other}"))),
                }
            }
            Command::Restore {
                copy: copy.clone(),
                mode,
                accept_partial,
            }
        }
        other => return Err(bad(&format!("unknown argument {other}"))),
    };
    Ok(cmd)
}

/// `2026-12-30 20:15 UTC (21:15 local)`, the local time from `offset` (`+HHMM`, as `date +%z`); UTC only without a
/// usable offset.
fn format_time(ms: i64, offset: Option<&str>) -> String {
    let hm = |ms: i64| {
        let s = ms.div_euclid(1000).rem_euclid(86_400);
        format!("{:02}:{:02}", s / 3600, s / 60 % 60)
    };
    let utc = format!("{} {} UTC", Day::from_ms_utc(ms), hm(ms));
    let parsed = offset.and_then(|o| {
        let (sign, digits) = match o.as_bytes().first()? {
            b'+' => (1, &o[1..]),
            b'-' => (-1, &o[1..]),
            _ => return None,
        };
        if digits.len() != 4 || !digits.bytes().all(|b| b.is_ascii_digit()) {
            return None;
        }
        let h: i64 = digits[..2].parse().ok()?;
        let m: i64 = digits[2..].parse().ok()?;
        Some(sign * (h * 3600 + m * 60) * 1000)
    });
    match parsed {
        Some(off) => format!("{utc} ({} local)", hm(ms + off)),
        None => utc,
    }
}

/// `1.2 MB`, `34 KB`, `512 B`.
fn size(bytes: u64) -> String {
    match bytes {
        b if b >= 1 << 20 => format!("{:.1} MB", b as f64 / f64::from(1 << 20)),
        b if b >= 1 << 10 => format!("{} KB", b >> 10),
        b => format!("{b} B"),
    }
}

/// `workoutd --list-backups`: every copy, newest first. Reads only, so it runs beside the server.
fn list_backups(config: &Config, offset: Option<&str>) -> i32 {
    let rows = match restore::list_backups(&config.data_dir) {
        Ok(rows) => rows,
        Err(e) => {
            eprintln!("the copies could not be listed: {e}");
            return 1;
        }
    };
    let mut table = vec![[
        "NAME".to_string(),
        "MADE".into(),
        "SIZE".into(),
        "RECORDS".into(),
        "SETS".into(),
        "PICTURES".into(),
        "ACCOUNTS".into(),
        "CHANGE LOG".into(),
    ]];
    for r in &rows {
        let f = &r.facts;
        let log = match (&r.problem, &r.coverage) {
            (Some(p), _) => p.clone(),
            (None, Coverage::Covered { entries }) => format!("covered: {entries} changes after it"),
            (None, Coverage::OtherLog) => "not covered: restores as it was".into(),
        };
        table.push([
            f.name.clone(),
            format_time(f.made_ms, offset),
            size(f.bytes),
            f.records.to_string(),
            f.sets.to_string(),
            f.pictures.to_string(),
            f.accounts.to_string(),
            log,
        ]);
    }
    let widths: Vec<usize> = (0..8)
        .map(|c| {
            table
                .iter()
                .map(|r| r[c].chars().count())
                .max()
                .unwrap_or(0)
        })
        .collect();
    for row in &table {
        let line: Vec<String> = row
            .iter()
            .zip(&widths)
            .map(|(cell, w)| format!("{cell:<w$}"))
            .collect();
        println!("{}", line.join("  ").trim_end());
    }
    if rows.is_empty() {
        println!("(no copies in {})", config.backup_dir().display());
    }
    0
}

/// `workoutd --remove-copy <name>`: a safety copy, an after-restore copy, a copy before a migration or a damaged folder.
fn remove_copy(config: &Config, name: &str) -> i32 {
    match restore::remove_copy(&config.data_dir, name) {
        Ok(bytes) => {
            println!("removed {name} ({})", size(bytes));
            0
        }
        Err(r) => {
            eprintln!("{r}");
            1
        }
    }
}

/// `workoutd --restore <copy>`: exit 0 restored, 1 refused, 2 failed before the swap (nothing changed), 3 restored with
/// `--accept-partial` leaving failed entries out.
fn run_restore(
    config: &Config,
    copy: String,
    mode: RestoreMode,
    accept_partial: bool,
    offset: Option<&str>,
) -> i32 {
    let lock = match restore::lock(&config.data_dir) {
        Ok(l) => l,
        Err(r) => {
            eprintln!("restore refused: {r}");
            return 1;
        }
    };
    let now_ms = SystemClock.now_ms();
    let req = RestoreRequest {
        data_dir: config.data_dir.clone(),
        copy,
        mode,
        accept_partial,
        now_ms,
    };
    let report = match restore::run(req, &lock) {
        Ok(r) => r,
        Err(RestoreError::Refused(r)) => {
            eprintln!("restore refused: {r}");
            return 1;
        }
        Err(RestoreError::BeforeSwap { error, failed }) => {
            eprintln!("restore failed: {error}");
            for (n, owner, e) in &failed {
                eprintln!("  change {n} ({owner:?}): {e}");
            }
            eprintln!("nothing was changed");
            return 2;
        }
    };
    println!("restored {} ({})", report.copy, format_time(now_ms, offset));
    match &report.safety {
        SafetyCopy::Copy(p) => println!("the database before the restore: {}", p.display()),
        SafetyCopy::Damaged(p) => println!(
            "the live database could not be read: its files are in {}",
            p.display()
        ),
    }
    if report.live_unreadable {
        println!(
            "the live database could not be read: every change after the copy was replayed, also any that may not \
             have been committed"
        );
    }
    if report.live_no_place {
        println!(
            "the live database has no change log place (from before version 4): no change log covers the copy"
        );
    }
    if let Some(log) = &report.log_replayed {
        println!("change log replayed: {log}");
    }
    let replayed: Vec<String> = report
        .replayed
        .iter()
        .map(|(o, n)| format!("{o:?} {n}"))
        .collect();
    println!(
        "changes replayed: {}",
        if replayed.is_empty() {
            "none".into()
        } else {
            replayed.join(", ")
        }
    );
    if report.not_replayed_server_edits > 0 {
        println!(
            "{} web and MCP edits since the copy were not brought back; the board and open browsers may still show \
             some of them",
            report.not_replayed_server_edits
        );
    }
    if !report.covered {
        println!(
            "an account removed, a password changed or a device revoked since {} is back as it was then: check these",
            report.copy
        );
        println!("every MCP token was revoked");
        if let Some(n) = report.records_left_out.filter(|n| *n > 0) {
            println!(
                "{n} records the replaced database had changed after the copy are not in the restored one (they \
                 are in the database before the restore)"
            );
        }
    }
    if let Some(after) = &report.after_copy {
        println!(
            "a new change log starts here; this restore is kept as {}",
            after.display()
        );
    }
    for (n, owner, e) in &report.failed {
        println!("left out: change {n} ({owner:?}): {e}");
    }
    println!("database id: {}", report.db_id);
    println!("accounts: {}", report.accounts.join(", "));
    let devices: Vec<String> = report
        .devices
        .iter()
        .filter(|d| !d.revoked)
        .map(|d| d.name.clone())
        .collect();
    println!("devices: {}", devices.join(", "));
    let tokens: Vec<String> = report.mcp_tokens.iter().map(|t| t.name.clone()).collect();
    println!("MCP tokens: {}", tokens.join(", "));
    println!("every web login has ended: log in again");
    if let workoutd::slices::db::files::Swapped::NotSynced(e) = &report.swapped {
        println!(
            "warning: the restore is done but the data folder could not be synced ({e}): a power cut now could undo \
             it; check the disk, then run the restore again if the server shows the old data"
        );
    }
    if report.failed.is_empty() { 0 } else { 3 }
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

#[cfg(test)]
mod tests {
    use super::*;

    fn args(a: &[&str]) -> Vec<String> {
        a.iter().map(|s| s.to_string()).collect()
    }

    #[test]
    fn restore_with_no_replay_parses() {
        assert_eq!(parse_args(args(&[])).unwrap(), Command::Serve);
        assert_eq!(
            parse_args(args(&["--restore", "2026-12-29", "--no-replay"])).unwrap(),
            Command::Restore {
                copy: "2026-12-29".into(),
                mode: RestoreMode::NoReplay,
                accept_partial: false
            }
        );
        assert_eq!(
            parse_args(args(&["--restore", "2026-12-29", "--accept-partial"])).unwrap(),
            Command::Restore {
                copy: "2026-12-29".into(),
                mode: RestoreMode::Default,
                accept_partial: true
            }
        );
        assert_eq!(
            parse_args(args(&["--list-backups"])).unwrap(),
            Command::ListBackups
        );
        assert_eq!(
            parse_args(args(&["--downgrade-to", "3"])).unwrap(),
            Command::Downgrade(3)
        );
    }

    #[test]
    fn an_unknown_argument_is_refused() {
        for a in [
            &["--nope"][..],
            &["--restore"],
            &["--restore", "x", "--yes"],
            &["--list-backups", "x"],
            &["--downgrade-to", "x"],
        ] {
            let e = parse_args(args(a)).unwrap_err();
            assert!(e.contains("usage:"), "{e}");
        }
    }

    #[test]
    fn remove_copy_needs_a_name() {
        assert!(parse_args(args(&["--remove-copy"])).is_err());
        assert_eq!(
            parse_args(args(&["--remove-copy", "before-restore-20261230T201500Z"])).unwrap(),
            Command::RemoveCopy("before-restore-20261230T201500Z".into())
        );
    }

    #[test]
    fn local_offset_formats_both_times() {
        // 2026-12-30 20:15 UTC.
        let ms = 1_798_661_700_000;
        assert_eq!(
            format_time(ms, Some("+0100")),
            "2026-12-30 20:15 UTC (21:15 local)"
        );
        assert_eq!(
            format_time(ms, Some("-0530")),
            "2026-12-30 20:15 UTC (14:45 local)"
        );
        assert_eq!(format_time(ms, None), "2026-12-30 20:15 UTC");
        assert_eq!(format_time(ms, Some("junk")), "2026-12-30 20:15 UTC");
    }
}
