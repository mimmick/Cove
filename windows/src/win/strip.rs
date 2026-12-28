//! The time and episode at the top of a fullscreen video, as on TVs. A small window of its own, so it never touches the page.
use super::*;
use windows::core::w;
use windows::Win32::Foundation::{COLORREF, HINSTANCE, LPARAM, LRESULT, POINT, WPARAM};
use windows::Win32::Graphics::Dwm::{DwmSetWindowAttribute, DWMWA_WINDOW_CORNER_PREFERENCE, DWMWCP_ROUND};
use windows::Win32::Graphics::Gdi::*;
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::UI::WindowsAndMessaging::*;

const STAYS: Duration = Duration::from_millis(3500);
#[derive(Default, Clone, PartialEq)]
struct Look {
    time: String,
    episode: String,
    playing: bool,
    /// Where the episode starts, and the scale of the screen.
    split: i32,
    scale: f64,
}
thread_local! { static LOOK: RefCell<Look> = RefCell::default(); }

fn font(scale: f64) -> HFONT {
    unsafe { CreateFontW((-17.0 * scale).round() as i32, 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, 0, w!("Segoe UI")) }
}
fn wide(dc: HDC, words: &str) -> i32 {
    let mut r = RECT::default();
    unsafe { DrawTextW(dc, &mut words.encode_utf16().collect::<Vec<_>>(), &mut r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX); }
    r.right
}
unsafe extern "system" fn draw(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    match msg {
        WM_MOUSEACTIVATE => return LRESULT(MA_NOACTIVATE as isize),
        WM_LBUTTONUP => {
            let x = (lp.0 & 0xffff) as i16 as i32;
            if LOOK.with(|l| x >= l.borrow().split) { later(|a| a.edit_episode(false)); }
        }
        WM_PAINT => {
            let look = LOOK.with(|l| l.borrow().clone());
            let mut paint = PAINTSTRUCT::default();
            let dc = BeginPaint(hwnd, &mut paint);
            let r = window::size(hwnd);
            let fill = |r: &RECT, color: u32| {
                let b = CreateSolidBrush(COLORREF(color));
                FillRect(dc, r, b);
                let _ = DeleteObject(b.into());
            };
            // Colors are 0xBBGGRR.
            fill(&r, 0x450326);
            let gap = (5.0 * look.scale).round() as i32;
            let mut chip = RECT { left: look.split, top: gap, right: r.right - gap, bottom: r.bottom - gap };
            fill(&chip, 0x762758);
            let f = font(look.scale);
            let old = SelectObject(dc, f.into());
            SetBkMode(dc, TRANSPARENT);
            let words = |text: &str, r: &mut RECT, color: u32| {
                SetTextColor(dc, COLORREF(color));
                DrawTextW(dc, &mut text.encode_utf16().collect::<Vec<_>>(), r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            };
            words(&look.time, &mut RECT { right: look.split, ..r }, if look.playing { 0xdaf491 } else { 0xfaebe1 });
            words(&look.episode, &mut chip, 0xffffff);
            SelectObject(dc, old);
            let _ = DeleteObject(f.into());
            let _ = EndPaint(hwnd, &paint);
        }
        _ => return DefWindowProcW(hwnd, msg, wp, lp),
    }
    LRESULT(0)
}

pub struct Strip {
    hwnd: HWND,
    until: Cell<Option<Instant>>,
    at: Cell<RECT>,
}
impl Strip {
    pub fn new(owner: HWND) -> Result<Strip> {
        unsafe {
            let instance: HINSTANCE = GetModuleHandleW(None)?.into();
            let class = WNDCLASSEXW {
                cbSize: size_of::<WNDCLASSEXW>() as u32, lpfnWndProc: Some(draw), hInstance: instance,
                hCursor: LoadCursorW(None, IDC_HAND)?, lpszClassName: w!("CoveStrip"), ..Default::default()
            };
            RegisterClassExW(&class);
            let hwnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, class.lpszClassName, None, WS_POPUP, 0, 0, 0, 0, Some(owner), None, Some(instance), None)?;
            // Windows 10 keeps square corners.
            let round = DWMWCP_ROUND;
            let _ = DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &round as *const _ as _, size_of_val(&round) as u32);
            Ok(Strip { hwnd, until: Cell::new(None), at: Cell::default() })
        }
    }
    pub fn hide(&self) {
        if self.until.take().is_some() { unsafe { let _ = ShowWindow(self.hwnd, SW_HIDE); } }
    }
    /// Its place in the app's window, empty while it is hidden.
    pub fn place(&self) -> RECT { if self.until.get().is_some() { self.at.get() } else { RECT::default() } }
    pub fn words(&self) -> String {
        if self.until.get().is_none() { return String::new(); }
        LOOK.with(|l| { let l = l.borrow(); format!("{} {}", l.time, l.episode) })
    }
    pub fn over(&self, x: i32, y: i32) -> bool {
        let r = self.place();
        (r.left..r.right).contains(&x) && (r.top..r.bottom).contains(&y)
    }
    pub fn over_episode(&self, x: i32, y: i32) -> bool {
        self.over(x, y) && x - self.at.get().left >= LOOK.with(|l| l.borrow().split)
    }
    fn paint(&self, owner: HWND, mut look: Look, show: bool) {
        unsafe {
            look.scale = window::scale(owner);
            let gap = |n: f64| (n * look.scale).round() as i32;
            let dc = GetDC(Some(self.hwnd));
            let f = font(look.scale);
            let old = SelectObject(dc, f.into());
            // The digits differ in width, so the strip only grows with the number of them.
            let steady: String = look.time.chars().map(|c| if c.is_ascii_digit() { '0' } else { c }).collect();
            look.split = wide(dc, &steady) + gap(30.0);
            let width = look.split + wide(dc, &look.episode) + gap(33.0);
            SelectObject(dc, old);
            let _ = DeleteObject(f.into());
            ReleaseDC(Some(self.hwnd), dc);
            if !show && LOOK.with(|l| *l.borrow() == look) { return; }
            let left = (window::size(owner).right - width) / 2;
            // Below the arrow, which can be anywhere along the top.
            let top = gap(ARROW.1 + 6.0);
            let r = RECT { left, top, right: left + width, bottom: top + gap(46.0) };
            LOOK.with(|l| *l.borrow_mut() = look);
            self.at.set(r);
            let mut p = POINT { x: left, y: top };
            let _ = ClientToScreen(owner, &mut p);
            let _ = SetWindowPos(self.hwnd, if show { Some(HWND_TOP) } else { None }, p.x, p.y, width, r.bottom - r.top,
                SWP_NOACTIVATE | if show { SWP_SHOWWINDOW } else { SWP_NOZORDER });
            let _ = InvalidateRect(Some(self.hwnd), None, false);
        }
    }
}
impl Player {
    fn strip_look(&self) -> Option<Look> {
        let s = self.s.borrow();
        let at = s.clock.now();
        let (season, episode) = s.detected();
        if !window::is_full() || self.expanded.get() || s.busy() || s.source.is_some() || !(s.playing || at > 0.0 || season > 0) { return None; }
        let t = at as i64;
        Some(Look {
            time: format!("{}  {}:{:02}", if s.playing { "Playing" } else { "Paused" }, t / 60, t % 60),
            episode: if season > 0 && episode > 0 { format!("S{season} E{episode}") } else { "Set episode".into() },
            playing: s.playing,
            ..Look::default()
        })
    }
    /// Shows the strip for a moment.
    pub fn strip_show(&self) {
        let Some(look) = self.strip_look() else { return };
        let hidden = self.strip.until.replace(Some(Instant::now() + STAYS)).is_none();
        self.strip.paint(self.window, look, hidden);
    }
    pub fn strip_tick(&self) {
        let Some(until) = self.strip.until.get() else { return };
        match self.strip_look() {
            Some(look) if Instant::now() < until => self.strip.paint(self.window, look, false),
            _ => self.strip.hide(),
        }
    }
    pub fn edit_episode(&self, pad: bool) {
        self.strip.hide();
        if pad {
            self.nav.set(true);
            pad::POINTER.store(false, Ordering::Relaxed);
            self.cursor.borrow().hide();
        }
        self.reveal();
        self.bar.focus();
        self.bar.run(if pad { "navigateBar(true);episode()" } else { "episode()" });
    }
}
