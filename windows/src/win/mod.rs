pub mod apps;
pub mod home;
pub mod link;
pub mod net;
pub mod pad;
pub mod player;
pub mod shield;
pub mod startup;
pub mod store;
pub mod prefs;
pub mod update;
pub mod view;
pub mod window;

use std::path::PathBuf;
use windows::core::{HSTRING, PCWSTR};
use windows::Win32::UI::Shell::ShellExecuteW;
use windows::Win32::UI::WindowsAndMessaging::{MessageBoxW, MB_ICONINFORMATION, SW_SHOWNORMAL};

include!(concat!(env!("OUT_DIR"), "/assets.rs"));

type Assets = &'static [(&'static str, &'static [u8])];
static BOX: std::sync::OnceLock<Assets> = std::sync::OnceLock::new();
/// Runs one of the two apps with the files that belong to it.
pub fn begin(assets: Assets, title: &str, app: fn() -> windows::core::Result<()>) {
    let _ = BOX.set(assets);
    // An experimental version that stops by itself leaves a note that can be sent along with a report.
    let named = title.to_owned();
    std::panic::set_hook(Box::new(move |p| {
        let _ = std::fs::write(data("").join("crash.txt"), format!("{named} {} for Windows\n{p}\n", crate::VERSION));
    }));
    unsafe {
        let _ = windows::Win32::System::Com::CoInitializeEx(None, windows::Win32::System::Com::COINIT_APARTMENTTHREADED);
        // Gives the taskbar button and the Start menu shortcut the same identity. A package has its own.
        if store::family().is_none() {
            let _ = windows::Win32::UI::Shell::SetCurrentProcessExplicitAppUserModelID(&HSTRING::from(if title == "Cove" { "Cove.Home" } else { "Cove.Player" }));
        }
    }
    if let Err(e) = app() {
        tell(title, &format!("{title} could not start. It needs Microsoft Edge WebView2, which comes with Windows 10 and 11 and can be installed again from microsoft.com.\n\n{e}"));
    }
}
/// A page file that ships inside the app.
pub fn asset(path: &str) -> Option<&'static [u8]> {
    BOX.get()?.iter().find(|(name, _)| *name == path).map(|(_, data)| *data)
}
pub fn text(path: &str) -> &'static str {
    asset(path).and_then(|d| std::str::from_utf8(d).ok()).unwrap_or_else(|| panic!("{path} is not in the app"))
}
pub fn mime(path: &str) -> &'static str {
    match path.rsplit('.').next().unwrap_or("").to_ascii_lowercase().as_str() {
        "html" => "text/html; charset=utf-8",
        "js" => "text/javascript; charset=utf-8",
        "css" => "text/css; charset=utf-8",
        "json" => "application/json; charset=utf-8",
        "svg" => "image/svg+xml",
        "png" => "image/png",
        "webp" => "image/webp",
        "gif" => "image/gif",
        "jpg" | "jpeg" => "image/jpeg",
        "bmp" => "image/bmp",
        _ => "text/plain; charset=utf-8",
    }
}
/// The folder this app may write to. A test can choose another one.
pub fn data(app: &str) -> PathBuf {
    let base = std::env::var_os("COVE_DATA").or(std::env::var_os("LOCALAPPDATA")).map_or_else(std::env::temp_dir, PathBuf::from);
    let dir = base.join("Cove").join(app);
    let _ = std::fs::create_dir_all(&dir);
    dir
}
/// Asks Windows to open an address, app or file the way the Start menu would.
pub fn open(target: &str) -> bool {
    let done = unsafe { ShellExecuteW(None, windows::core::w!("open"), &HSTRING::from(target), PCWSTR::null(), PCWSTR::null(), SW_SHOWNORMAL) };
    done.0 as usize > 32
}
pub fn tell(title: &str, text: &str) {
    unsafe { MessageBoxW(None, &HSTRING::from(text), &HSTRING::from(title), MB_ICONINFORMATION) };
}
pub fn now() -> i64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_millis() as i64)
}
/// A random name that a web page cannot guess.
pub fn token() -> String {
    let mut bytes = [0u8; 16];
    let guid = windows::core::GUID::new().map(|g| g.to_u128()).unwrap_or_else(|_| now() as u128);
    bytes.copy_from_slice(&guid.to_be_bytes());
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}
/// Text as a JavaScript string.
pub fn js(text: &str) -> String {
    serde_json::Value::from(text).to_string().replace('\u{2028}', "\\u2028").replace('\u{2029}', "\\u2029")
}
/// The notices that ship with an app, and its privacy page.
pub fn release_notes(app: &str) -> String {
    let edition = if crate::STORE { "Microsoft Store" } else { "GitHub" };
    format!("{app} {} for Windows, experimental ({edition})\n\n{}\n\n{}", crate::VERSION, text("PRIVACY.txt"), text("NOTICE.txt"))
}
/// Where Windows keeps one of Cove's own apps, or nothing when it is not installed.
pub fn installed(app: &crate::release::App) -> Option<PathBuf> {
    use windows::Win32::System::Registry::HKEY_CURRENT_USER;
    apps::registry(HKEY_CURRENT_USER, &format!("Software\\Cove\\{}", app.file), "Path")
        .map(PathBuf::from)
        .or_else(|| std::env::current_exe().ok()?.parent().map(|d| d.join(format!("{}.exe", app.file))))
        .filter(|p| p.is_file())
}
/// Starts one of Cove's own apps with a message for it.
pub fn launch(id: &str, message: &serde_json::Value) -> bool {
    let Some(app) = crate::release::app(id) else { return false };
    let words = link::arguments(message);
    if let Some(own) = store::family() {
        // Two apps from the Store know each other by the publisher they share.
        let part = if app.id == crate::release::HOME { "Cove" } else { app.file };
        if store::sibling(&own, app.package).is_some_and(|f| store::activate(&format!("{f}!{part}"), &words.join(" "))) {
            return true;
        }
    }
    installed(app).is_some_and(|p| std::process::Command::new(p).args(words).spawn().is_ok())
}
