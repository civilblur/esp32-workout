use rand::RngCore;
use sha2::{Digest, Sha256};

pub const SEED_WRITER: &str = "00000000000000000000000000000000";

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

/// `bytes` random bytes from rand's ThreadRng (a CSPRNG seeded from the OS), as lowercase hex.
pub fn random_hex(bytes: usize) -> String {
    let mut buf = vec![0u8; bytes];
    rand::rng().fill_bytes(&mut buf);
    hex(&buf)
}

pub fn sha256_hex(data: impl AsRef<[u8]>) -> String {
    hex(&Sha256::digest(data.as_ref()))
}

/// Exactly 32 characters of `[0-9a-f]`.
pub fn is_id(s: &str) -> bool {
    s.len() == 32
        && s.bytes()
            .all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b))
}

/// First 32 hex characters of SHA-256 of `sibyl-seed/<kind>/<slug>`.
pub fn seed_id(kind: &str, slug: &str) -> String {
    sha256_hex(format!("sibyl-seed/{kind}/{slug}"))[..32].to_string()
}
