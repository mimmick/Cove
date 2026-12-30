//! The app's own window, and a way for other threads to run something on its thread.
use std::cell::{Cell, RefCell};
use std::collections::VecDeque;
use std::rc::Rc;
use std::sync::atomic::{AtomicIsize, Ordering};
use std::sync::Mutex;
use windows::core::{w, Result, HSTRING, PCWSTR};
use windows::Win32::Foundation::{HINSTANCE, HWND, LPARAM, LRESULT, RECT, WPARAM};
use windows::Win32::Graphics::Dwm::{DwmSetWindowAttribute, DWMWA_CAPTION_COLOR, DWMWA_USE_IMMERSIVE_DARK_MODE};
use windows::Win32::Graphics::Gdi::{CreateSolidBrush, GetMonitorInfoW, InvalidateRect, MonitorFromWindow, MONITORINFO, MONITOR_DEFAULTTONEAREST};
use windows::Win32::Foundation::COLORREF;
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::System::Threading::{AttachThreadInput, GetCurrentThreadId};
use windows::Win32::UI::HiDpi::{GetDpiForWindow, SetProcessDpiAwarenessContext, DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2};
use windows::Win32::UI::WindowsAndMessaging::*;

type Job = Box<dyn FnOnce() + Send>;
static JOBS: Mutex<VecDeque<Job>> = Mutex::new(VecDeque::new());
static MAIN: AtomicIsize = AtomicIsize::new(0);
const RUN: u32 = WM_APP + 1;

/// Runs a job on the window's thread.
pub fn post(job: impl FnOnce() + Send + 'static) {
    if let Ok(mut jobs) = JOBS.lock() {
        jobs.push_back(Box::new(job));
    }
    let main = main_window();
    if !main.is_invalid() {
        unsafe { let _ = PostMessageW(Some(main), RUN, WPARAM(0), LPARAM(0)); }
    }
}
fn run_jobs() {
    loop {
        let Some(job) = JOBS.lock().ok().and_then(|mut j| j.pop_front()) else { return };
        job();
    }
}
pub fn main_window() -> HWND {
    HWND(MAIN.load(Ordering::Relaxed) as *mut _)
}
/// Whether the person is using this app right now.
pub fn in_front() -> bool {
    let front = unsafe { GetForegroundWindow() };
    !front.is_invalid() && front == main_window()
}

pub trait Events {
    fn resized(&self);
    fn moved(&self) {}
    fn active(&self, on: bool);
    fn minimized(&self, on: bool);
    /// Someone closes the window, which is still there.
    fn leaving(&self) {}
    /// The window is about to go.
    fn closing(&self);
}
thread_local! {
    static EVENTS: RefCell<Option<Rc<dyn Events>>> = const { RefCell::new(None) };
    static BEFORE: Cell<Option<(WINDOWPLACEMENT, i32)>> = const { Cell::new(None) };
}
pub fn listen(to: Rc<dyn Events>) {
    EVENTS.with(|e| *e.borrow_mut() = Some(to));
}
fn events() -> Option<Rc<dyn Events>> {
    EVENTS.with(|e| e.try_borrow().ok().and_then(|e| e.clone()))
}

unsafe extern "system" fn procedure(hwnd: HWND, message: u32, w: WPARAM, l: LPARAM) -> LRESULT {
    match message {
        RUN => run_jobs(),
        WM_MOVE => { if let Some(e) = events() { e.moved(); } }
        WM_SIZE => {
            if let Some(e) = events() {
                let small = w.0 as u32 == SIZE_MINIMIZED;
                e.minimized(small);
                if !small {
                    e.resized();
                }
            }
        }
        WM_ACTIVATE => {
            if let Some(e) = events() {
                let on = (w.0 & 0xffff) as u32 != WA_INACTIVE;
                post(move || if let Some(e) = events() { e.active(on) });
                let _ = e;
            }
        }
        WM_DPICHANGED => {
            let r = &*(l.0 as *const RECT);
            let _ = SetWindowPos(hwnd, None, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        WM_GETMINMAXINFO => {
            let info = &mut *(l.0 as *mut MINMAXINFO);
            info.ptMinTrackSize.x = 640;
            info.ptMinTrackSize.y = 400;
        }
        WM_CLOSE | WM_ENDSESSION => {
            if message == WM_CLOSE || w.0 != 0 {
                // Nothing may keep a closed app running, or the next start would talk to an app without a window.
                super::link::deafen();
                // Only the app in front may choose the next one, so this comes before hiding.
                if message == WM_CLOSE && in_front() { if let Some(e) = events() { e.leaving(); } }
                let _ = ShowWindow(hwnd, SW_HIDE);
                std::thread::spawn(|| {
                    std::thread::sleep(std::time::Duration::from_secs(8));
                    std::process::exit(0);
                });
                if let Some(e) = events() {
                    e.closing();
                }
                let _ = DestroyWindow(hwnd);
            }
        }
        WM_DESTROY => PostQuitMessage(0),
        _ => return DefWindowProcW(hwnd, message, w, l),
    }
    LRESULT(0)
}

pub struct Look {
    pub class: PCWSTR,
    pub title: &'static str,
    /// Colors are 0xBBGGRR, as Windows has them.
    pub back: u32,
}
pub fn create(look: &Look) -> Result<HWND> {
    unsafe {
        let _ = SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        let instance: HINSTANCE = GetModuleHandleW(None)?.into();
        let icon = LoadIconW(Some(instance), PCWSTR(1 as *const u16)).unwrap_or_default();
        let class = WNDCLASSEXW {
            cbSize: size_of::<WNDCLASSEXW>() as u32,
            lpfnWndProc: Some(procedure),
            hInstance: instance,
            hIcon: icon,
            hIconSm: icon,
            hCursor: LoadCursorW(None, IDC_ARROW)?,
            hbrBackground: CreateSolidBrush(COLORREF(look.back)),
            lpszClassName: look.class,
            ..Default::default()
        };
        RegisterClassExW(&class);
        let hwnd = CreateWindowExW(WINDOW_EX_STYLE(0), look.class, &HSTRING::from(look.title), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
            CW_USEDEFAULT, CW_USEDEFAULT, 1280, 800, None, None, Some(instance), None)?;
        let (dark, color) = (1i32, look.back);
        let _ = DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark as *const _ as _, 4);
        let _ = DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &color as *const _ as _, 4);
        MAIN.store(hwnd.0 as isize, Ordering::Relaxed);
        Ok(hwnd)
    }
}
pub fn size(hwnd: HWND) -> RECT {
    let mut r = RECT::default();
    unsafe { let _ = GetClientRect(hwnd, &mut r); }
    r
}
pub fn scale(hwnd: HWND) -> f64 {
    f64::from(unsafe { GetDpiForWindow(hwnd) }.max(96)) / 96.0
}
pub fn is_full() -> bool {
    BEFORE.with(|b| b.get().is_some())
}
/// Covers the whole screen, or goes back to where the window was.
pub fn full(hwnd: HWND, on: bool) {
    if on == is_full() {
        return;
    }
    unsafe {
        if on {
            let mut place = WINDOWPLACEMENT { length: size_of::<WINDOWPLACEMENT>() as u32, ..Default::default() };
            let mut screen = MONITORINFO { cbSize: size_of::<MONITORINFO>() as u32, ..Default::default() };
            let style = GetWindowLongW(hwnd, GWL_STYLE);
            if GetWindowPlacement(hwnd, &mut place).is_err() || !GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mut screen).as_bool() {
                return;
            }
            BEFORE.with(|b| b.set(Some((place, style))));
            SetWindowLongW(hwnd, GWL_STYLE, style & !(WS_OVERLAPPEDWINDOW.0 as i32));
            let r = screen.rcMonitor;
            let _ = SetWindowPos(hwnd, Some(HWND_TOP), r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        } else if let Some((place, style)) = BEFORE.with(|b| b.take()) {
            SetWindowLongW(hwnd, GWL_STYLE, style | (WS_OVERLAPPEDWINDOW.0 as i32));
            let _ = SetWindowPlacement(hwnd, &place);
            let _ = SetWindowPos(hwnd, None, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
        let _ = InvalidateRect(Some(hwnd), None, true);
    }
}
pub fn show(hwnd: HWND) {
    unsafe {
        let _ = ShowWindow(hwnd, if IsIconic(hwnd).as_bool() { SW_RESTORE } else { SW_SHOW });
        let front = GetForegroundWindow();
        if front == hwnd || SetForegroundWindow(hwnd).as_bool() && GetForegroundWindow() == hwnd { return; }
        // Windows can refuse this to an app that was not used last. Sharing the input of the app in front allows it.
        let (own, other) = (GetCurrentThreadId(), GetWindowThreadProcessId(front, None));
        if other != 0 && other != own && !IsHungAppWindow(front).as_bool() && AttachThreadInput(own, other, true).as_bool() {
            let _ = BringWindowToTop(hwnd);
            let _ = SetForegroundWindow(hwnd);
            let _ = AttachThreadInput(own, other, false);
        }
    }
}
/// Brings the other app forward. The app in front may always do this, while the other one may be refused.
pub fn raise(class: PCWSTR) {
    unsafe {
        let Ok(hwnd) = FindWindowW(class, None) else { return };
        if IsIconic(hwnd).as_bool() { let _ = ShowWindowAsync(hwnd, SW_RESTORE); }
        let _ = SetForegroundWindow(hwnd);
    }
}
pub fn maximize(hwnd: HWND) {
    unsafe { let _ = ShowWindow(hwnd, SW_SHOWMAXIMIZED); }
}
pub fn close() {
    unsafe { let _ = PostMessageW(Some(main_window()), WM_CLOSE, WPARAM(0), LPARAM(0)); }
}
pub fn title(hwnd: HWND, text: &str) {
    unsafe { let _ = SetWindowTextW(hwnd, &HSTRING::from(text)); }
}
/// Handles messages until the window closes.
pub fn run() {
    run_jobs();
    let mut m = MSG::default();
    unsafe {
        while GetMessageW(&mut m, None, 0, 0).as_bool() {
            let _ = TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
}
pub const HOME_CLASS: PCWSTR = w!("CoveHome");
pub const PLAYER_CLASS: PCWSTR = w!("CovePlayer");
