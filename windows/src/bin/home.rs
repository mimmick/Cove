#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]
fn main() {
    #[cfg(windows)]
    cove::win::begin(cove::win::HOME, "Cove", cove::win::home::main);
}
