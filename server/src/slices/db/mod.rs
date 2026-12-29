//! The store kernel: the database, its errors and the daily backup.

pub mod backup;
mod error;

pub use error::StoreError;
