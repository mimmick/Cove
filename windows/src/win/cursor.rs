//! A click-through layer above both WebViews. Never move or inject into the desktop mouse.
use super::{view::View, window};
use serde_json::json;
use webview2_com::CallDevToolsProtocolMethodCompletedHandler;
use windows::core::{w, HSTRING, Result};
use windows::Win32::Foundation::*;
use windows::Win32::Graphics::Gdi::*;
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::UI::WindowsAndMessaging::*;

unsafe extern "system" fn draw(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    match msg {
        WM_TIMER => {
            let _ = KillTimer(Some(hwnd), 1);
            let _ = ShowWindow(hwnd, SW_HIDE);
        }
        WM_PAINT => {
            let mut paint = PAINTSTRUCT::default();
            let dc = BeginPaint(hwnd, &mut paint);
            let r = window::size(hwnd);
            let old = SelectObject(dc, GetStockObject(NULL_PEN));
            for (pct, color) in [(0, 0x202020), (11, 0xffffff), (26, 0xdd3377)] {
                let d = pct * r.right / 100;
                let brush = CreateSolidBrush(COLORREF(color));
                let prev = SelectObject(dc, brush.into());
                let _ = Ellipse(dc, d, d, r.right-d, r.bottom-d);
                SelectObject(dc, prev);
                let _ = DeleteObject(brush.into());
            }
            SelectObject(dc, old);
            let _ = EndPaint(hwnd, &paint);
        }
        _ => return DefWindowProcW(hwnd, msg, wp, lp),
    }
    LRESULT(0)
}

pub struct Cursor {
    dot: HWND,
    pub(super) position: Option<(i32,i32)>,
    held_bar: Option<bool>,
}
impl Cursor {
    pub fn new(owner: HWND) -> Result<Self> {
        unsafe {
            let instance: HINSTANCE = GetModuleHandleW(None)?.into();
            let class = WNDCLASSEXW {
                cbSize: size_of::<WNDCLASSEXW>() as u32, lpfnWndProc: Some(draw),
                hInstance: instance, lpszClassName: w!("CovePadCursor"),
                hbrBackground: HBRUSH(GetStockObject(BLACK_BRUSH).0),
                style: CS_HREDRAW | CS_VREDRAW, ..Default::default()
            };
            RegisterClassExW(&class);
            let dot = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                class.lpszClassName, None, WS_POPUP, 0,0,0,0,Some(owner),None,Some(instance),None)?;
            SetLayeredWindowAttributes(dot, COLORREF(0), 255, LWA_COLORKEY)?;
            Ok(Self { dot, position: None, held_bar: None })
        }
    }

    /// A press that started on Cove's own controls.
    pub fn on_bar(&self) -> bool { self.held_bar == Some(true) }
    pub fn hide(&self) {
        unsafe { let _ = ShowWindow(self.dot, SW_HIDE); }
    }

    pub fn input(&mut self, page: &View, bar: &View, dx: i32, dy: i32, wheel: i32, button: Option<bool>, cancel: bool) {
        let owner = window::main_window();
        let r = window::size(owner);
        let scale = window::scale(owner);
        let mut bounds = RECT::default();
        unsafe { let _ = page.area.Bounds(&mut bounds); }
        let previous = self.position;
        let (x,y) = previous.unwrap_or((r.right/2,r.bottom/2));
        let x = (x+dx).clamp(0,(r.right-1).max(0));
        let y = (y+dy).clamp(0,(r.bottom-1).max(0));
        self.position = Some((x,y));
        if cancel { self.hide(); }
        if button == Some(false) && self.held_bar.is_none() { return; }
        // Clamped movement at a window edge, or a zero delta, is not page input.
        if !cancel && button.is_none() && wheel == 0 && previous == Some((x,y)) { return; }
        let mut controls = RECT::default();
        let mut visible = windows::core::BOOL(0);
        unsafe {
            let _ = bar.area.Bounds(&mut controls);
            let _ = bar.area.IsVisible(&mut visible);
        }
        // The controls live in a child window, and the narrow fullscreen one follows the mouse.
        let mut corner = POINT::default();
        unsafe {
            let mut host = HWND::default();
            if bar.area.ParentWindow(&mut host).is_ok() { MapWindowPoints(Some(host), Some(owner), std::slice::from_mut(&mut corner)); }
        }
        controls.left = corner.x;
        controls.right += controls.left;
        let over_bar = self.held_bar.unwrap_or(visible.as_bool() && y < controls.bottom
            && (controls.left..controls.right).contains(&x));
        let view = if over_bar { bar } else { page };
        let kind = match button {
            Some(true) => { self.held_bar = Some(over_bar); view.focus(); "mousePressed" }
            Some(false) => { self.held_bar = None; "mouseReleased" }
            None if wheel != 0 => "mouseWheel",
            None => "mouseMoved",
        };
        let held = self.held_bar.is_some();
        let mut data = json!({"type":kind,"x":if cancel {-100.0} else {(x-if over_bar {controls.left} else {0}) as f64/scale},
            "y":(y-if over_bar {0} else {bounds.top}) as f64/scale,
            "button":if button.is_some() || held {"left"} else {"none"},
            "buttons":if held {1} else {0},"clickCount":if button.is_some(){1}else{0}});
        if wheel != 0 { data["deltaX"]=0.into(); data["deltaY"]=(-wheel).into(); }
        unsafe {
            let _ = view.web.CallDevToolsProtocolMethod(w!("Input.dispatchMouseEvent"), &HSTRING::from(data.to_string()),
                &CallDevToolsProtocolMethodCompletedHandler::create(Box::new(|_,_| Ok(()))));
            if cancel { return; }
            let mut p = POINT {x,y};
            let size = (19.0*scale).round() as i32;
            if ClientToScreen(owner,&mut p).as_bool() {
                let _ = SetWindowPos(self.dot, Some(HWND_TOP),p.x-size/2,p.y-size/2,size,size,SWP_NOACTIVATE|SWP_SHOWWINDOW);
            }
            if held { let _ = KillTimer(Some(self.dot),1); }
            else { SetTimer(Some(self.dot),1,3000,None); }
        }
    }
}
