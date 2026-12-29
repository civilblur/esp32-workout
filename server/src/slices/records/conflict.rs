//! The one conflict rule (R9). `protocol/fixtures/conflicts.json` is the test every
//! implementation of it must pass.

use crate::protocol::Record;

/// What the rule compares of a record version.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Version<'a> {
    pub changed_at_ms: i64,
    pub approx: bool,
    pub writer: &'a str,
}

impl Version<'_> {
    pub fn of(r: &Record) -> Version<'_> {
        Version {
            changed_at_ms: r.changed_at_ms,
            approx: r.approx,
            writer: &r.writer,
        }
    }
}

/// Does `incoming` replace `stored`? Later time wins; on equal time an exact time beats an
/// approximate one; then the higher writer wins; a full tie keeps the stored version.
pub fn wins(incoming: &Version, stored: &Version) -> bool {
    if incoming.changed_at_ms != stored.changed_at_ms {
        return incoming.changed_at_ms > stored.changed_at_ms;
    }
    if incoming.approx != stored.approx {
        return !incoming.approx;
    }
    incoming.writer > stored.writer
}
