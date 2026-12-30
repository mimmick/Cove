//! Cove and Cove Player for Windows. The pages, parsers and ad blocker are shared with the TV versions in ../android-test.
pub mod address;
pub mod catalog;
pub mod episode;
pub mod release;
pub mod steam;
pub mod stores;
pub mod viewing;
#[cfg(any(windows, test))]
mod pointer;

/// True in the package made for the Microsoft Store.
pub const STORE: bool = cfg!(feature = "store");
pub const VERSION: &str = env!("CARGO_PKG_VERSION");

#[cfg(windows)]
pub mod win;
