//! A click-through, non-activating app-local tint; does not change the desktop's color settings.
use super::window;
use serde_json::{json, Value};
use std::cell::{Cell, RefCell};
use std::time::{Duration, Instant};
use windows::core::w;
use windows::Win32::Foundation::*;
use windows::Win32::Graphics::Gdi::*;
use windows::Win32::System::{LibraryLoader::GetModuleHandleW, SystemInformation::GetLocalTime};
use windows::Win32::UI::WindowsAndMessaging::*;

fn settings(v: &Value) -> Value {
    let n = |k: &str, default: i64, max: i64| v[k].as_i64().unwrap_or(default).clamp(0,max);
    json!({"mode":n("mode",0,2),"strength":n("strength",35,100),"start":n("start",1320,1439),"end":n("end",420,1439)})
}
fn inside(at: i64, start: i64, end: i64) -> bool {
    start != end && if start < end { at >= start && at < end } else { at >= start || at < end }
}
unsafe extern "system" fn procedure(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    match msg {
        WM_NCHITTEST => LRESULT(HTTRANSPARENT as isize),
        WM_MOUSEACTIVATE => LRESULT(MA_NOACTIVATE as isize),
        _ => DefWindowProcW(hwnd,msg,wp,lp)
    }
}
pub struct Night {
    owner: HWND,
    pane: Cell<Option<HWND>>,
    config: RefCell<Value>,
    alpha: Cell<u8>,
    geometry: Cell<Option<(i32,i32,i32,i32)>>,
    last: Cell<Option<Instant>>,
}
impl Night {
    pub fn new(owner: HWND, v: &Value) -> Self {
        Self {owner, pane: Cell::new(None), config: RefCell::new(settings(v)), alpha: Cell::new(0), geometry: Cell::new(None), last: Cell::new(None)}
    }
    pub fn settings(&self) -> Value { self.config.borrow().clone() }
    pub fn set(&self, v: &Value) -> Value {
        let next=settings(v);
        *self.config.borrow_mut()=next.clone();
        self.update(true);
        next
    }
    fn window(&self) -> Option<HWND> {
        if self.pane.get().is_some() { return self.pane.get(); }
        unsafe {
            let instance: HINSTANCE=GetModuleHandleW(None).ok()?.into();
            let class=WNDCLASSEXW {cbSize:size_of::<WNDCLASSEXW>() as u32, lpfnWndProc:Some(procedure), hInstance:instance,
                lpszClassName:w!("CoveNightTint"), hbrBackground:CreateSolidBrush(COLORREF(0x289bff)), ..Default::default()};
            RegisterClassExW(&class);
            let pane=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
                class.lpszClassName,None,WS_POPUP,0,0,0,0,Some(self.owner),None,Some(instance),None).ok()?;
            self.pane.set(Some(pane));Some(pane)
        }
    }
    pub fn update(&self, force: bool) {
        let cfg=self.config.borrow();
        let mode=cfg["mode"].as_i64().unwrap_or(0);
        if mode==0 && self.alpha.get()==0 {return}
        if !force && self.last.get().is_some_and(|t|t.elapsed()<Duration::from_millis(250)){return}
        self.last.set(Some(Instant::now()));
        let on=window::in_front() && unsafe{!IsIconic(self.owner).as_bool()} && (mode==1 || mode==2 && {
            let d=unsafe{GetLocalTime()};
            inside(i64::from(d.wHour)*60+i64::from(d.wMinute),cfg["start"].as_i64().unwrap_or(1320),cfg["end"].as_i64().unwrap_or(420))
        });
        let alpha=if on { (cfg["strength"].as_i64().unwrap_or(35)*153/100) as u8 } else {0};
        if alpha==0 {
            if self.alpha.replace(0)>0 {if let Some(p)=self.pane.get(){unsafe{let _=ShowWindow(p,SW_HIDE);}}}
            self.geometry.set(None);return
        }
        let Some(pane)=self.window() else {return};
        let size=window::size(self.owner);
        let mut corner=POINT::default();
        unsafe {
            if !ClientToScreen(self.owner,&mut corner).as_bool(){return}
            let geo=(corner.x,corner.y,size.right,size.bottom);
            let old=self.alpha.replace(alpha);
            if old!=alpha {let _=SetLayeredWindowAttributes(pane,COLORREF(0),alpha,LWA_ALPHA);}
            if self.geometry.replace(Some(geo))!=Some(geo)||old==0 {
                let _=SetWindowPos(pane,Some(HWND_TOP),geo.0,geo.1,geo.2,geo.3,SWP_NOACTIVATE|SWP_SHOWWINDOW);
            }
        }
    }
}
#[cfg(test)]
mod tests {
    use super::inside;
    #[test] fn crosses_midnight(){assert!(inside(23*60,22*60,7*60));assert!(inside(6*60,22*60,7*60));assert!(!inside(7*60,22*60,7*60));assert!(!inside(12*60,22*60,7*60));assert!(inside(600,540,660));assert!(!inside(600,600,600));}
}
