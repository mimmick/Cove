//! What lies over the top of a fullscreen video, as on TVs: the time with the episode, and the arrow that opens the controls.
//! Colors, sizes and times are those of MediaStrip, TopBar and BrowserActivity in the TV version. Both are small windows of their own, so they never touch the page.
use super::draw::Canvas;
use super::*;
use windows::core::{w, PCWSTR};
use windows::Win32::Foundation::{HINSTANCE, LPARAM, LRESULT, POINT, WPARAM};
use windows::Win32::Graphics::Gdi::ClientToScreen;
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::UI::WindowsAndMessaging::*;

/// The time goes away this long after the top edge or the episode was last pointed at.
const STAYS: Duration = Duration::from_millis(3500);
/// The arrow leaves with a mouse that rests.
const RESTS: Duration = Duration::from_secs(3);
/// How close to the top the pointer has to be.
const EDGE: f64 = 8.0;
/// Half the width of the arrow, and its height.
const ARROW: (f64, f64) = (27.0, 26.0);
const HEIGHT: f64 = 54.0;

#[derive(Default, Clone, PartialEq)]
struct Look {
    time: String,
    episode: String,
    playing: bool,
    /// The pointer is on the episode.
    hot: bool,
    /// Where the episode starts, and the scale of the screen.
    split: i32,
    scale: f64,
}
thread_local! { static LOOK: RefCell<Look> = RefCell::default(); }

unsafe extern "system" fn procedure(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    match msg {
        WM_MOUSEACTIVATE => return LRESULT(MA_NOACTIVATE as isize),
        WM_LBUTTONUP => {
            let x = (lp.0 & 0xffff) as i16 as i32;
            let arrow = app().is_some_and(|a| hwnd == a.strip.arrow);
            later(move |a| {
                if arrow { a.reveal(); a.bar.focus(); }
                else if LOOK.with(|l| x >= l.borrow().split) { a.edit_episode(false); }
            });
        }
        WM_SETCURSOR => {
            let hand = app().is_some_and(|a| hwnd == a.strip.hwnd) && LOOK.with(|l| l.borrow().hot);
            if let Ok(c) = LoadCursorW(None, if hand { IDC_HAND } else { IDC_ARROW }) { SetCursor(Some(c)); }
            return LRESULT(1);
        }
        _ => return DefWindowProcW(hwnd, msg, wp, lp),
    }
    LRESULT(0)
}

pub struct Strip {
    hwnd: HWND,
    arrow: HWND,
    until: Cell<Option<Instant>>,
    at: Cell<RECT>,
    arrow_until: Cell<Option<Instant>>,
    /// The middle of the arrow. It follows the mouse along the top.
    middle: Cell<i32>,
    /// The scale that the arrow was drawn for.
    drawn: Cell<f64>,
    pointer: Cell<(i32, i32)>,
}
impl Strip {
    pub fn new(owner: HWND) -> Result<Strip> {
        unsafe {
            let instance: HINSTANCE = GetModuleHandleW(None)?.into();
            let make = |name: PCWSTR| {
                let class = WNDCLASSEXW { cbSize: size_of::<WNDCLASSEXW>() as u32, lpfnWndProc: Some(procedure), hInstance: instance, lpszClassName: name, ..Default::default() };
                RegisterClassExW(&class);
                CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, name, None, WS_POPUP, 0, 0, 0, 0, Some(owner), None, Some(instance), None)
            };
            Ok(Strip { hwnd: make(w!("CoveStrip"))?, arrow: make(w!("CoveArrow"))?, until: Cell::new(None), at: Cell::default(), arrow_until: Cell::new(None),
                middle: Cell::new(0), drawn: Cell::new(0.0), pointer: Cell::new((-1, -1)) })
        }
    }
    fn hide_time(&self) {
        if self.until.take().is_some() { unsafe { let _ = ShowWindow(self.hwnd, SW_HIDE); } }
    }
    fn hide_arrow(&self) {
        if self.arrow_until.take().is_some() { unsafe { let _ = ShowWindow(self.arrow, SW_HIDE); } }
    }
    pub fn hide(&self) {
        self.hide_time();
        self.hide_arrow();
    }
    pub fn arrow_shown(&self) -> bool { self.arrow_until.get().is_some() }
    /// Its place in the app's window, empty while it is hidden.
    pub fn place(&self) -> RECT { if self.until.get().is_some() { self.at.get() } else { RECT::default() } }
    pub fn words(&self) -> String {
        if self.until.get().is_none() { return String::new(); }
        LOOK.with(|l| { let l = l.borrow(); format!("{} {}", l.time, l.episode) })
    }
    pub fn hot(&self) -> bool { self.until.get().is_some() && LOOK.with(|l| l.borrow().hot) }
    pub fn over_episode(&self, x: i32, y: i32) -> bool {
        let r = self.place();
        let gap = (5.0 * LOOK.with(|l| l.borrow().scale)).round() as i32;
        (r.left + LOOK.with(|l| l.borrow().split)..r.right - gap).contains(&x) && (r.top + gap..r.bottom - gap).contains(&y)
    }
    fn paint(&self, owner: HWND, mut look: Look, show: bool) {
        look.scale = window::scale(owner);
        look.split = LOOK.with(|l| l.borrow().split);
        if !show && LOOK.with(|l| *l.borrow() == look) { return; }
        let px = |n: f64| (n * look.scale).round();
        let Some(ruler) = Canvas::new(1, 1) else { return };
        let size = px(15.0) as f32;
        // The digits differ in width, so the strip only grows with the number of them.
        let steady: String = look.time.chars().map(|c| if c.is_ascii_digit() { '0' } else { c }).collect();
        let time = f64::from(ruler.text(&steady, false, size, [0.0; 4], None)).ceil();
        let chip = (f64::from(ruler.text(&look.episode, true, size, [0.0; 4], None)).ceil() + px(20.0)).max(px(88.0));
        let split = px(5.0) + px(12.0) + time + px(8.0) + px(5.0);
        let (width, height) = (split + chip + px(5.0), px(HEIGHT));
        look.split = split as i32;
        let Some(c) = Canvas::new(width as i32, height as i32) else { return };
        let (radius, thin) = (px(10.0) as f32, px(1.0).max(1.0) as f32);
        c.pane([0.0, 0.0, width as f32, height as f32], radius, (0xe52a4058, 0xec0b162b), Some((0x557bdfe1, thin)));
        c.text(&look.time, false, size, [px(17.0) as f32, 0.0, time as f32, height as f32], Some(if look.playing { 0xff91f4da } else { 0xffe1ebfa }));
        let place = [split as f32, px(5.0) as f32, chip as f32, px(44.0) as f32];
        let (colors, edge) = if look.hot { ((0xb65699a7, 0xbd245779), 0xd49dfff7) } else { ((0x605f829f, 0x34253355), 0x58cdeaff) };
        c.pane(place, radius, colors, Some((edge, thin)));
        c.text(&look.episode, true, size, place, Some(0xffffffff));
        let left = (window::size(owner).right - width as i32) / 2;
        // Below the arrow, which can be anywhere along the top.
        let top = px(ARROW.1 + 6.0) as i32;
        self.at.set(RECT { left, top, right: left + width as i32, bottom: top + height as i32 });
        LOOK.with(|l| *l.borrow_mut() = look);
        self.put(owner, self.hwnd, Some(&c), left, top, show);
    }
    /// Places one of the two windows. The controller's pointer stays above them.
    fn put(&self, owner: HWND, hwnd: HWND, picture: Option<&Canvas>, x: i32, y: i32, show: bool) {
        unsafe {
            let mut p = POINT { x, y };
            let _ = ClientToScreen(owner, &mut p);
            if let Some(c) = picture { c.show(hwnd, p.x, p.y); }
            let above = FindWindowW(w!("CovePadCursor"), None).ok().filter(|h| GetWindow(*h, GW_OWNER).is_ok_and(|o| o == owner));
            let _ = SetWindowPos(hwnd, if show { Some(above.unwrap_or(HWND_TOP)) } else { None }, p.x, p.y, 0, 0,
                SWP_NOACTIVATE | SWP_NOSIZE | if show { SWP_SHOWWINDOW } else { SWP_NOZORDER });
        }
    }
    fn point(&self, owner: HWND) {
        let scale = window::scale(owner);
        let px = |n: f64| (n * scale).round() as f32;
        let hidden = self.arrow_until.replace(Some(Instant::now() + RESTS)).is_none();
        let picture = (self.drawn.replace(scale) != scale).then(|| {
            let (width, height, middle) = (px(ARROW.0) * 2.0, px(ARROW.1), px(ARROW.0));
            let c = Canvas::new(width as i32, height as i32)?;
            c.pane([0.0, -px(14.0), width, height + px(14.0)], px(14.0), (0xf5101e32, 0xf5101e32), None);
            c.line(&[(middle - px(8.0), px(9.0)), (middle, px(16.0)), (middle + px(8.0), px(9.0))], 0xff95fff0, px(3.0));
            Some(c)
        }).flatten();
        self.put(owner, self.arrow, picture.as_ref(), self.arrow_left(owner), 0, hidden);
    }
    pub fn arrow_left(&self, owner: HWND) -> i32 {
        let half = (ARROW.0 * window::scale(owner)).round() as i32;
        (self.middle.get() - half).clamp(0, (window::size(owner).right - half * 2).max(0))
    }
}
impl Player {
    pub fn over_arrow(&self, x: i32, y: i32) -> bool {
        let scale = window::scale(self.window);
        let left = self.strip.arrow_left(self.window);
        self.strip.arrow_shown() && (left..left + (ARROW.0 * scale).round() as i32 * 2).contains(&x) && (0..(ARROW.1 * scale).round() as i32).contains(&y)
    }
    /// The mouse or the controller's pointer moved.
    pub fn edge(&self, x: i32, y: i32) {
        self.strip.pointer.set((x, y));
        if !window::is_full() || self.s.borrow().busy() || self.typing.open() || self.expanded.get() { return; }
        let top = (0..=(EDGE * window::scale(self.window)) as i32).contains(&y) && (0..window::size(self.window).right).contains(&x);
        if top { self.strip.middle.set(x); }
        if top || self.over_arrow(x, y) { self.strip.point(self.window); } else { self.strip.hide_arrow(); }
        if top || self.strip.over_episode(x, y) { self.strip_show(); }
    }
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
            hot: { let (x, y) = self.strip.pointer.get(); self.strip.over_episode(x, y) },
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
        if self.strip.arrow_until.get().is_some_and(|t| Instant::now() >= t) { self.strip.hide_arrow(); }
        let Some(until) = self.strip.until.get() else { return };
        match self.strip_look() {
            Some(look) if Instant::now() < until => self.strip.paint(self.window, look, false),
            _ => self.strip.hide_time(),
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
        self.bar.run(if pad { "navigateBar(true);episode(true)" } else { "episode()" });
    }
}
