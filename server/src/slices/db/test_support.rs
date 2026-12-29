//! A credential for the slices' own unit tests: live until `end`.

use super::{Credential, Reader, StoreError, sealed};
use std::sync::atomic::{AtomicBool, Ordering};

pub struct TestWho(AtomicBool);

impl TestWho {
    pub fn live() -> TestWho {
        TestWho(AtomicBool::new(true))
    }
    pub fn ended() -> TestWho {
        TestWho(AtomicBool::new(false))
    }
    pub fn end(&self) {
        self.0.store(false, Ordering::SeqCst);
    }
}

impl sealed::Sealed for TestWho {}

impl Credential for TestWho {
    fn is_live(&self, _: &Reader<'_>, _: i64) -> Result<bool, StoreError> {
        Ok(self.0.load(Ordering::SeqCst))
    }
    fn id_scope(&self) -> String {
        "test:1".into()
    }
}
