mod common;

use common::*;
use std::collections::HashMap;
use std::path::Path;
use workoutd::config::Config;
use workoutd::slices::db::Store;
use workoutd::slices::db::StoreError;
use workoutd::slices::db::backup::backup_once;
use workoutd::slices::home_assistant::address::AddressPolicy;
use workoutd::slices::home_assistant::seams::{
    erase_session_file as erase, read_session_file as read, write_session_file as write,
};
use workoutd::slices::home_assistant::secret::Secret;
use workoutd::slices::home_assistant::url::{normalize_ha_url, normalize_ha_url_for};
use workoutd::slices::home_assistant::{HaEnvLogin, StartupChoice, startup_choice};
use workoutd::slices::home_assistant::{HaSessionFile, MadeBy};

const PLANTED: &str = "planted-refresh-token-7f3a9c";
const FILE: &str = "home-assistant.json";

fn session() -> HaSessionFile {
    HaSessionFile {
        url: "http://192.168.1.20:8123".into(),
        username: "fake-user".into(),
        access_token: Secret::from("fake-access-token"),
        refresh_token: Secret::from(PLANTED),
        expires_at_ms: T0 + 1_800_000,
        made_by: MadeBy::Env,
    }
}

#[cfg(unix)]
fn mode(path: &Path) -> u32 {
    use std::os::unix::fs::PermissionsExt;
    std::fs::metadata(path).unwrap().permissions().mode() & 0o777
}

#[test]
fn urls_are_normalised() {
    for (input, url) in [
        ("192.168.1.20", "http://192.168.1.20:8123"),
        (
            "  homeassistant.local \n",
            "http://homeassistant.local:8123",
        ),
        ("192.168.1.20:80", "http://192.168.1.20:80"),
        ("192.168.1.20/", "http://192.168.1.20:8123"),
        ("ha.lan/base/", "http://ha.lan:8123/base"),
        ("https://ha.example/", "https://ha.example"),
        ("http://ha.example//", "http://ha.example"),
    ] {
        assert_eq!(normalize_ha_url(input).unwrap(), url, "{input:?}");
    }
    for input in ["", "   ", "/", "ftp://x", "http://", "https:///", "ws://ha"] {
        assert!(normalize_ha_url(input).is_err(), "{input:?}");
    }
}

#[test]
fn urls_at_refused_addresses_are_refused() {
    for input in [
        "http://127.0.0.1:8123",
        "127.0.0.1",
        "http://127.1:8123",
        "http://169.254.169.254",
        "http://[::1]:8123",
        "http://[::ffff:127.0.0.1]",
        "http://[::ffff:169.254.169.254]:8123",
        "http://0.0.0.0",
        "http://[::]:8123",
        "http://224.0.0.251:8123",
        "http://255.255.255.255",
        "http://[fe80::1]:8123",
        "http://[ff02::1]:8123",
    ] {
        assert!(normalize_ha_url(input).is_err(), "{input:?}");
    }
    for (input, url) in [
        ("192.168.1.20", "http://192.168.1.20:8123"),
        ("http://10.0.0.5:8123", "http://10.0.0.5:8123"),
        ("172.16.0.1", "http://172.16.0.1:8123"),
        ("https://[fc00::1]", "https://[fc00::1]"),
        ("https://93.184.216.34", "https://93.184.216.34"),
    ] {
        assert_eq!(normalize_ha_url(input).unwrap(), url, "{input:?}");
    }
    // The test escape allows loopback only.
    let tests = AddressPolicy::loopback_for_tests();
    assert!(normalize_ha_url_for("http://127.0.0.1:8123", tests).is_ok());
    assert!(normalize_ha_url_for("http://[::1]:8123", tests).is_ok());
    assert!(normalize_ha_url_for("http://169.254.169.254", tests).is_err());
    assert!(normalize_ha_url_for("http://0.0.0.0", tests).is_err());
}

#[test]
fn urls_with_a_login_in_them_are_refused() {
    for input in [
        "http://user:pass@ha.lan:8123",
        "https://user@ha.example",
        "user:pass@192.168.1.20",
        "user@ha.lan/base",
    ] {
        assert!(normalize_ha_url(input).is_err(), "{input:?}");
    }
    // An `@` after the host is a path, not a login.
    assert_eq!(
        normalize_ha_url("http://ha.lan:8123/a@b").unwrap(),
        "http://ha.lan:8123/a@b"
    );
}

#[test]
fn a_user_name_in_the_url_is_refused() {
    assert!(normalize_ha_url("http://a@b").is_err());
}

#[test]
fn a_user_name_and_password_in_the_url_are_refused() {
    assert!(normalize_ha_url("http://user:pw@h").is_err());
}

#[test]
fn a_backslash_in_the_url_is_refused() {
    // The HTTP client reads `\` as `/` (host `x`); a split by hand would see a login for host `y`.
    assert!(normalize_ha_url("http://x\\@y").is_err());
    assert!(normalize_ha_url("http://x\\y").is_err());
}

#[test]
fn an_empty_login_or_port_in_the_url_is_refused() {
    for input in ["http://@h", "http://:@h", "http://h:"] {
        assert!(normalize_ha_url(input).is_err(), "{input:?}");
    }
}

#[test]
fn a_url_without_a_host_is_refused() {
    assert!(normalize_ha_url("http://:8123").is_err());
}

#[test]
fn a_query_in_the_url_is_refused() {
    assert!(normalize_ha_url("http://h?q").is_err());
    assert!(normalize_ha_url("h?q").is_err());
}

#[test]
fn a_fragment_in_the_url_is_refused() {
    assert!(normalize_ha_url("http://h#f").is_err());
    assert!(normalize_ha_url("http://h:8123/base#f").is_err());
}

#[test]
fn a_secret_never_prints() {
    let s = Secret::from("abc");
    assert_eq!(format!("{s:?}"), "***");
    assert_eq!(format!("{s}"), "***");
    assert_eq!(s.expose(), "abc");
    let file = format!("{:?}", session());
    assert!(!file.contains(PLANTED) && !file.contains("fake-access-token"));
}

#[test]
fn write_then_read_round_trip() {
    let dir = temp_dir();
    assert_eq!(read(&dir).unwrap(), None);
    // A leftover of a crashed write, readable by all, does not get in the way.
    std::fs::write(dir.join("home-assistant.json.tmp"), b"stale").unwrap();

    write(&dir, &session()).unwrap();
    assert_eq!(read(&dir).unwrap(), Some(session()));
    #[cfg(unix)]
    assert_eq!(mode(&dir.join(FILE)), 0o600);
    assert!(!dir.join("home-assistant.json.tmp").exists());

    let mut next = session();
    next.access_token = Secret::from("fake-access-token-2");
    write(&dir, &next).unwrap();
    assert_eq!(read(&dir).unwrap(), Some(next));
}

#[cfg(unix)]
#[test]
fn read_takes_others_off_the_file() {
    use std::os::unix::fs::PermissionsExt;
    let dir = temp_dir();
    write(&dir, &session()).unwrap();
    std::fs::set_permissions(dir.join(FILE), std::fs::Permissions::from_mode(0o644)).unwrap();
    read(&dir).unwrap();
    assert_eq!(mode(&dir.join(FILE)), 0o600);
}

#[test]
fn erase_removes_the_tokens_and_takes_a_missing_file() {
    let dir = temp_dir();
    erase(&dir).unwrap();
    write(&dir, &session()).unwrap();
    std::fs::write(dir.join("home-assistant.json.tmp"), PLANTED).unwrap();
    erase(&dir).unwrap();
    assert_eq!(std::fs::read_dir(&dir).unwrap().count(), 0);
    assert_eq!(read(&dir).unwrap(), None);
}

#[test]
fn a_corrupt_file_is_an_error_that_does_not_quote_it() {
    let dir = temp_dir();
    for text in [
        format!("{{\"url\":\"{PLANTED}"),
        format!("{{\"expires_at_ms\":\"{PLANTED}\"}}"),
    ] {
        std::fs::write(dir.join(FILE), text).unwrap();
        let e: StoreError = read(&dir).unwrap_err();
        assert!(!format!("{e} {e:?}").contains(PLANTED), "{e}");
    }
}

#[test]
fn session_file_not_in_backup() {
    let data = temp_dir();
    write(&data, &session()).unwrap();
    let store = std::sync::Arc::new(Store::open(&data.join("workout.db")).unwrap());
    records_of(&store).apply_seed().unwrap();
    let backups = data.join("backup");
    let copy = backup_once(&store, &backups, "2026-12-24").unwrap();

    for entry in std::fs::read_dir(&backups).unwrap() {
        let name = entry.unwrap().file_name().into_string().unwrap();
        assert!(!name.contains("home-assistant"), "{name}");
    }
    let bytes = std::fs::read(copy).unwrap();
    assert!(
        !bytes
            .windows(PLANTED.len())
            .any(|w| w == PLANTED.as_bytes())
    );
}

const ENV: [(&str, &str); 3] = [
    ("WORKOUTD_HA_URL", "192.168.1.20"),
    ("WORKOUTD_HA_USERNAME", "fake-user"),
    ("WORKOUTD_HA_PASSWORD", "fake-password"),
];

fn config(vars: &[(&str, &str)]) -> Config {
    let m: HashMap<&str, &str> = vars.iter().copied().collect();
    Config::from_vars(|k| m.get(k).map(|v| v.to_string())).unwrap()
}

fn env_login(url: &str, username: &str) -> HaEnvLogin {
    HaEnvLogin {
        url: url.into(),
        username: username.into(),
        password: Secret::from("fake-password"),
    }
}

#[test]
fn env_login_needs_all_three() {
    assert_eq!(
        config(&ENV).ha_login,
        Some(env_login("192.168.1.20", "fake-user"))
    );
    assert_eq!(config(&[]).ha_login, None);
    for i in 0..ENV.len() {
        let mut missing = ENV.to_vec();
        missing.remove(i);
        assert_eq!(config(&missing).ha_login, None, "without {}", ENV[i].0);
        let mut empty = ENV;
        empty[i].1 = "";
        assert_eq!(config(&empty).ha_login, None, "empty {}", ENV[i].0);
    }
    // A bad URL is reported by the login, it does not stop the server.
    let mut bad = ENV;
    bad[0].1 = "ftp://x";
    assert!(config(&bad).ha_login.is_some());
}

#[test]
fn a_partly_set_env_login_is_reported_by_name_only() {
    // All three or none: nothing to report.
    assert_eq!(config(&ENV).ha_login_incomplete, None);
    assert_eq!(config(&[]).ha_login_incomplete, None);
    let words = ["url", "username", "secret"];
    for i in 0..ENV.len() {
        // One missing (unset or empty): named.
        for missing in [
            ENV.iter()
                .enumerate()
                .filter(|(j, _)| *j != i)
                .map(|(_, v)| *v)
                .collect::<Vec<_>>(),
            ENV.iter()
                .map(|&(k, v)| if k == ENV[i].0 { (k, "") } else { (k, v) })
                .collect(),
        ] {
            let c = config(&missing);
            assert_eq!(c.ha_login, None);
            let line = c.ha_login_incomplete.expect("reported");
            assert_eq!(
                line,
                format!("env login incomplete; ignored (missing: {})", words[i])
            );
        }
        // Only one set: the two others named, in order.
        let c = config(&[ENV[i]]);
        let others: Vec<&str> = (0..3).filter(|j| *j != i).map(|j| words[j]).collect();
        assert_eq!(
            c.ha_login_incomplete.as_deref(),
            Some(
                format!(
                    "env login incomplete; ignored (missing: {})",
                    others.join(", ")
                )
                .as_str()
            )
        );
    }
    // Names only: no value, and none of the words the owner greps the logs for (R31).
    let line = config(&ENV[..2]).ha_login_incomplete.unwrap();
    for word in [
        "192.168.1.20",
        "fake-user",
        "fake-password",
        "token",
        "password",
    ] {
        assert!(!line.to_lowercase().contains(word), "{line}");
    }
}

#[test]
fn config_debug_hides_the_password() {
    let text = format!("{:?}", config(&ENV));
    assert!(!text.contains("fake-password"), "{text}");
    assert!(text.contains("password: ***"), "{text}");
}

#[test]
fn the_session_file_wins_only_for_the_same_login() {
    use StartupChoice::{LoginWithEnv, Nothing, UseFile};
    let file = session();
    let same = env_login("192.168.1.20/", "fake-user");
    let other_url = env_login("192.168.1.21", "fake-user");
    let other_user = env_login("192.168.1.20", "other-user");
    let bad_url = env_login("ftp://x", "fake-user");

    assert_eq!(startup_choice(Some(&file), Some(&same)), UseFile);
    assert_eq!(startup_choice(Some(&file), Some(&other_url)), LoginWithEnv);
    assert_eq!(startup_choice(Some(&file), Some(&other_user)), LoginWithEnv);
    assert_eq!(startup_choice(Some(&file), Some(&bad_url)), LoginWithEnv);
    assert_eq!(startup_choice(None, Some(&same)), LoginWithEnv);
    assert_eq!(startup_choice(None, Some(&bad_url)), LoginWithEnv);
    assert_eq!(startup_choice(Some(&file), None), UseFile);
    assert_eq!(startup_choice(None, None), Nothing);
}

#[test]
fn a_web_logins_file_wins_over_any_env_login() {
    let web = HaSessionFile {
        made_by: MadeBy::Web,
        ..session()
    };
    for env in [
        env_login("192.168.1.20", "fake-user"),
        env_login("192.168.1.21", "fake-user"),
        env_login("192.168.1.20", "other-user"),
        env_login("ftp://x", "fake-user"),
    ] {
        assert_eq!(
            startup_choice(Some(&web), Some(&env)),
            StartupChoice::UseFile
        );
    }
}

#[test]
fn a_file_from_before_made_by_reads_as_the_env_logins() {
    let dir = temp_dir();
    let json = format!(
        r#"{{"url":"http://192.168.1.20:8123","username":"fake-user","access_token":"a","refresh_token":"{PLANTED}","expires_at_ms":1}}"#
    );
    write(&dir, &session()).unwrap();
    std::fs::write(dir.join(FILE), json).unwrap();
    let read_back = read(&dir).unwrap().unwrap();
    assert_eq!(read_back.made_by, MadeBy::Env);
    // And a web login's file says so.
    let web = HaSessionFile {
        made_by: MadeBy::Web,
        ..session()
    };
    write(&dir, &web).unwrap();
    assert_eq!(read(&dir).unwrap().unwrap().made_by, MadeBy::Web);
    let text = std::fs::read_to_string(dir.join(FILE)).unwrap();
    assert!(text.contains(r#""made_by":"web""#), "{text}");
}
