//! Test seams of `devices` (spec "Test seams"). Nothing in `src/` uses them (boundary rule 6).

use super::{DeviceAuth, Devices};

/// The paired device of a token, as the extractor makes it (panics when there is none).
pub fn device_auth(d: &Devices, token: &str) -> DeviceAuth {
    d.authenticate(token).unwrap().expect("a paired device")
}
