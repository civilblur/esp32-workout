//! `workoutd --restore`, `--downgrade-to` and `--list-backups` as the owner runs them: the real binary on a temp data
//! folder and a free port. Every server started here is stopped by its pid.

mod common;

use std::io::{Read, Write};
use std::path::Path;
use std::process::{Child, Command, Output, Stdio};
use std::time::{Duration, Instant};

fn free_port() -> u16 {
    std::net::TcpListener::bind("127.0.0.1:0")
        .unwrap()
        .local_addr()
        .unwrap()
        .port()
}

fn workoutd(dir: &Path, port: u16) -> Command {
    let mut c = Command::new(env!("CARGO_BIN_EXE_workoutd"));
    c.env("WORKOUT_DATA_DIR", dir)
        .env("WORKOUT_LISTEN", format!("127.0.0.1:{port}"))
        .env_remove("WORKOUTD_HA_URL")
        .env_remove("WORKOUTD_LOCAL_OFFSET");
    c
}

fn health(port: u16) -> Option<u16> {
    let mut s = std::net::TcpStream::connect(("127.0.0.1", port)).ok()?;
    s.set_read_timeout(Some(Duration::from_secs(5))).ok()?;
    s.write_all(b"GET /api/v1/health HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n")
        .ok()?;
    let mut text = String::new();
    s.read_to_string(&mut text).ok()?;
    text.split_whitespace().nth(1)?.parse().ok()
}

/// A server on `dir`, up (health 200) before this returns.
struct Server(Child, u16);

impl Server {
    fn start(dir: &Path) -> Server {
        let port = free_port();
        let child = workoutd(dir, port)
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .spawn()
            .unwrap();
        let s = Server(child, port);
        let until = Instant::now() + Duration::from_secs(120);
        while health(port) != Some(200) {
            assert!(Instant::now() < until, "the server did not come up");
            std::thread::sleep(Duration::from_millis(100));
        }
        s
    }

    /// Stops it by its pid (SIGTERM, a graceful stop) and waits.
    fn stop(mut self) {
        Command::new("kill")
            .arg(self.0.id().to_string())
            .status()
            .unwrap();
        self.0.wait().unwrap();
    }
}

impl Drop for Server {
    fn drop(&mut self) {
        let _ = self.0.kill();
        let _ = self.0.wait();
    }
}

fn run(dir: &Path, args: &[&str]) -> Output {
    workoutd(dir, free_port()).args(args).output().unwrap()
}

fn today() -> String {
    let ms = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .unwrap()
        .as_millis() as i64;
    workoutd::day::Day::from_ms_utc(ms).to_string()
}

#[test]
fn restore_while_the_server_runs_exits_1() {
    let dir = common::temp_dir();
    let server = Server::start(&dir);
    let out = run(&dir, &["--restore", &today()]);
    assert_eq!(out.status.code(), Some(1));
    let err = String::from_utf8_lossy(&out.stderr);
    assert!(err.contains("the server is running"), "{err}");
    server.stop();
}

#[test]
fn downgrade_while_the_server_runs_exits_1() {
    let dir = common::temp_dir();
    let server = Server::start(&dir);
    let out = run(&dir, &["--downgrade-to", "3"]);
    assert_eq!(out.status.code(), Some(1));
    let err = String::from_utf8_lossy(&out.stderr);
    assert!(err.contains("the server is running"), "{err}");
    server.stop();
}

#[test]
fn list_backups_runs_while_the_server_runs() {
    let dir = common::temp_dir();
    let server = Server::start(&dir);
    // The first backup runs in the background once the server is up.
    let copy = dir.join("backup").join(format!("workout-{}.db", today()));
    let until = Instant::now() + Duration::from_secs(60);
    while !copy.exists() {
        assert!(Instant::now() < until, "no backup was written");
        std::thread::sleep(Duration::from_millis(100));
    }
    let out = run(&dir, &["--list-backups"]);
    assert_eq!(
        out.status.code(),
        Some(0),
        "{}",
        String::from_utf8_lossy(&out.stderr)
    );
    let text = String::from_utf8_lossy(&out.stdout);
    assert!(text.contains("NAME"), "{text}");
    assert!(text.contains(&format!("workout-{}.db", today())), "{text}");
    assert!(text.contains("covered: "), "{text}");
    server.stop();
}

#[test]
fn a_restore_exits_0_and_the_server_starts_on_it() {
    let dir = common::temp_dir();
    let server = Server::start(&dir);
    let copy = dir.join("backup").join(format!("workout-{}.db", today()));
    let until = Instant::now() + Duration::from_secs(60);
    while !copy.exists() {
        assert!(Instant::now() < until, "no backup was written");
        std::thread::sleep(Duration::from_millis(100));
    }
    server.stop();
    let out = run(&dir, &["--restore", &today()]);
    let text = String::from_utf8_lossy(&out.stdout);
    assert_eq!(
        out.status.code(),
        Some(0),
        "{text}{}",
        String::from_utf8_lossy(&out.stderr)
    );
    assert!(
        text.contains("every web login has ended: log in again"),
        "{text}"
    );
    let server = Server::start(&dir);
    assert_eq!(health(server.1), Some(200));
    server.stop();
}

#[test]
fn a_server_beside_an_unreadable_log_folder_starts_and_says_it_is_quarantined() {
    let dir = common::temp_dir();
    let folder = "e".repeat(32);
    std::fs::create_dir_all(dir.join("changes").join(&folder)).unwrap();
    let port = free_port();
    let mut child = workoutd(&dir, port)
        .stdout(Stdio::null())
        .stderr(Stdio::piped())
        .spawn()
        .unwrap();
    let until = Instant::now() + Duration::from_secs(120);
    while health(port) != Some(200) {
        assert!(
            Instant::now() < until && child.try_wait().unwrap().is_none(),
            "the server did not come up"
        );
        std::thread::sleep(Duration::from_millis(100));
    }
    Command::new("kill")
        .arg(child.id().to_string())
        .status()
        .unwrap();
    let out = child.wait_with_output().unwrap();
    let err = String::from_utf8_lossy(&out.stderr);
    assert!(
        err.contains(&folder) && err.contains("quarantined"),
        "{err}"
    );
}
