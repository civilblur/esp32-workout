//! Every Home Assistant log line goes through `line`: to stderr, and to a capture buffer a test can read (Review Focus
//! "no token in logs or errors"). A line never holds a token, a password, a code or a URL: callers pass error codes,
//! user names and plain words only.

use std::sync::Mutex;

static CAPTURE: Mutex<Option<Vec<String>>> = Mutex::new(None);

pub fn line(text: &str) {
    eprintln!("home assistant: {text}");
    if let Some(lines) = CAPTURE.lock().unwrap_or_else(|e| e.into_inner()).as_mut() {
        lines.push(text.to_string());
    }
}

/// For tests: from now on every line is also kept (by every test in the process).
pub fn capture_start() {
    CAPTURE
        .lock()
        .unwrap_or_else(|e| e.into_inner())
        .get_or_insert_with(Vec::new);
}

/// For tests: the lines kept since `capture_start`.
pub fn captured() -> Vec<String> {
    CAPTURE
        .lock()
        .unwrap_or_else(|e| e.into_inner())
        .clone()
        .unwrap_or_default()
}
