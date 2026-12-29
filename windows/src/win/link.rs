//! Short messages between Cove and Cove Player on this PC, and between a second start of one of them and the first.
use serde_json::Value;
use std::cell::{Cell, RefCell};
use std::rc::Rc;
use windows::core::{w, HSTRING, PCWSTR};
use windows::Win32::Foundation::{HWND, LPARAM, LRESULT, WPARAM};
use windows::Win32::System::DataExchange::COPYDATASTRUCT;
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::UI::WindowsAndMessaging::*;

pub const HOME: PCWSTR = w!("CoveHomeLink");
pub const PLAYER: PCWSTR = w!("CovePlayerLink");
const MARK: usize = 0x434f5645;
const LONGEST: usize = 1 << 20;

type Heard = Rc<dyn Fn(Value)>;
thread_local! {
    static HEARD: RefCell<Option<Heard>> = const { RefCell::new(None) };
    static EAR: Cell<HWND> = const { Cell::new(HWND(std::ptr::null_mut())) };
}

unsafe extern "system" fn procedure(hwnd: HWND, message: u32, w: WPARAM, l: LPARAM) -> LRESULT {
    if message != WM_COPYDATA {
        return DefWindowProcW(hwnd, message, w, l);
    }
    let data = &*(l.0 as *const COPYDATASTRUCT);
    let size = data.cbData as usize;
    if data.dwData != MARK || size > LONGEST || data.lpData.is_null() {
        return LRESULT(0);
    }
    let bytes = std::slice::from_raw_parts(data.lpData as *const u8, size);
    let Ok(value) = serde_json::from_slice::<Value>(bytes) else { return LRESULT(0) };
    // The sender waits for this to return, so the work itself comes later.
    super::window::post(move || {
        if let Some(f) = HEARD.with(|h| h.borrow().clone()) {
            f(value);
        }
    });
    LRESULT(1)
}
/// Starts listening under a name that the other app knows.
pub fn listen(name: PCWSTR, heard: impl Fn(Value) + 'static) {
    HEARD.with(|h| *h.borrow_mut() = Some(Rc::new(heard)));
    unsafe {
        let Ok(module) = GetModuleHandleW(None) else { return };
        let class = WNDCLASSW { lpfnWndProc: Some(procedure), hInstance: module.into(), lpszClassName: name, ..Default::default() };
        RegisterClassW(&class);
        if let Ok(ear) = CreateWindowExW(WINDOW_EX_STYLE(0), name, &HSTRING::new(), WINDOW_STYLE(0), 0, 0, 0, 0, Some(HWND_MESSAGE), None, Some(module.into()), None) { EAR.set(ear); }
    }
}
/// Stops listening, so a message sent while this app closes starts it again.
pub fn deafen() {
    let ear = EAR.replace(HWND::default());
    if !ear.is_invalid() { unsafe { let _ = DestroyWindow(ear); } }
}
/// Sends something that the other app should show, and brings it forward.
pub fn show(name: PCWSTR, message: &Value) -> bool {
    let heard = send(name, message);
    if heard { super::window::raise(if name == HOME { super::window::HOME_CLASS } else { super::window::PLAYER_CLASS }); }
    heard
}
/// False when the other app is not open.
pub fn send(name: PCWSTR, message: &Value) -> bool {
    unsafe {
        let Ok(to) = FindWindowExW(Some(HWND_MESSAGE), None, name, PCWSTR::null()) else { return false };
        let mut owner = 0;
        GetWindowThreadProcessId(to, Some(&mut owner));
        let _ = AllowSetForegroundWindow(owner);
        let text = message.to_string();
        let data = COPYDATASTRUCT { dwData: MARK, cbData: text.len() as u32, lpData: text.as_ptr() as *mut _ };
        let mut answer = 0;
        SendMessageTimeoutW(to, WM_COPYDATA, WPARAM(0), LPARAM(&data as *const _ as isize), SMTO_ABORTIFHUNG, 3000, Some(&mut answer));
        answer == 1
    }
}
/// A message given to an app when it starts.
pub fn argument() -> Option<Value> {
    use base64::Engine;
    let all: Vec<String> = std::env::args().collect();
    let at = all.iter().position(|a| a == "--message")?;
    let bytes = base64::engine::general_purpose::URL_SAFE_NO_PAD.decode(all.get(at + 1)?).ok()?;
    serde_json::from_slice(&bytes).ok()
}
pub fn arguments(message: &Value) -> [String; 2] {
    use base64::Engine;
    ["--message".into(), base64::engine::general_purpose::URL_SAFE_NO_PAD.encode(message.to_string())]
}
