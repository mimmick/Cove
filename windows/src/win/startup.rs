//! Opening Cove when Windows starts. Only the person turns this on, and Windows' own Startup settings show it.
use super::store;
use windows::core::{w, HSTRING, PCWSTR};
use windows::ApplicationModel::{StartupTask, StartupTaskState};
use windows::Win32::Foundation::ERROR_SUCCESS;
use windows::Win32::System::Registry::*;

const KEY: PCWSTR = w!("Software\\Microsoft\\Windows\\CurrentVersion\\Run");
const NAME: PCWSTR = w!("Cove");
fn task() -> windows::core::Result<StartupTask> {
    StartupTask::GetAsync(&HSTRING::from("CoveStartup"))?.join()
}
pub fn on() -> bool {
    if store::family().is_some() {
        return task().and_then(|t| t.State()).is_ok_and(|s| s == StartupTaskState::Enabled || s == StartupTaskState::EnabledByPolicy);
    }
    unsafe { RegGetValueW(HKEY_CURRENT_USER, KEY, NAME, RRF_RT_REG_SZ, None, None, None) == ERROR_SUCCESS }
}
/// False when Windows did not allow the change.
pub fn set(enable: bool) -> bool {
    if store::family().is_some() {
        let Ok(t) = task() else { return false };
        if !enable {
            return t.Disable().is_ok();
        }
        return t.RequestEnableAsync().and_then(|r| r.join()).is_ok_and(|s| s == StartupTaskState::Enabled);
    }
    let Ok(exe) = std::env::current_exe() else { return false };
    unsafe {
        if !enable {
            return RegDeleteKeyValueW(HKEY_CURRENT_USER, KEY, NAME) == ERROR_SUCCESS;
        }
        let text: Vec<u16> = format!("\"{}\"", exe.display()).encode_utf16().chain([0]).collect();
        RegSetKeyValueW(HKEY_CURRENT_USER, KEY, NAME, REG_SZ.0, Some(text.as_ptr() as *const _), (text.len() * 2) as u32) == ERROR_SUCCESS
    }
}
