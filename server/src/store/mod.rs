//! The tables still to move into their slices (plan 1 Tasks 6–9).

pub mod accounts;
pub mod devices;
pub mod ha_options;
pub mod pictures;

pub use crate::slices::db::{SCHEMA_VERSION, Store};
