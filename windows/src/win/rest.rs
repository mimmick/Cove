//! Hides the real mouse pointer after three quiet seconds, like the controller's. The desktop's own pointer is never changed.
use super::View;
use std::cell::{Cell, RefCell};
use std::time::{Duration, Instant};
use webview2_com::Microsoft::Web::WebView2::Win32::*;
use webview2_com::{ExecuteScriptCompletedHandler, FrameDestroyedEventHandler};
use windows::core::{Interface, HSTRING};

const QUIET: Duration = Duration::from_secs(3);
/// A style sheet of its own leaves the page's elements alone. An important rule in a layer wins over the page's rules.
const CODE: &str = "(()=>{const k=Symbol.for('cove.rest'),d=document;let s=window[k];if(!s){if(!ON)return;s=new CSSStyleSheet();s.replaceSync('@layer cove-rest{*,*::before,*::after{cursor:none!important}}');Object.defineProperty(window,k,{value:s})}const old=d.adoptedStyleSheets;if(old.includes(s)===ON)return;const a=[...old].filter(x=>x!==s);d.adoptedStyleSheets=ON?[s,...a]:a})()";

#[derive(Default)]
pub struct Rest {
    since: Cell<Option<Instant>>,
    /// What the pages were last told, if they all know it.
    told: Cell<Option<bool>>,
    frames: RefCell<Vec<(usize, ICoreWebView2Frame2)>>,
    next: Cell<usize>,
}
impl Rest {
    pub fn resting(&self) -> bool { self.told.get() == Some(true) }
    /// A new page or frame shows the pointer until it is told otherwise.
    pub fn again(&self) { self.told.set(None); }
    pub fn each(&self, f: impl Fn(&ICoreWebView2Frame2)) { for x in self.frames.borrow().iter() { f(&x.1); } }
    pub fn frame(&self, f: &ICoreWebView2Frame) {
        let id = self.next.replace(self.next.get() + 1);
        let Ok(two) = f.cast::<ICoreWebView2Frame2>() else { return };
        self.frames.borrow_mut().push((id, two));
        let mut token = 0;
        unsafe {
            let _ = f.add_Destroyed(&FrameDestroyedEventHandler::create(Box::new(move |_, _| {
                if let Some(a) = super::app() { a.rest.frames.borrow_mut().retain(|f| f.0 != id); }
                Ok(())
            })), &mut token);
        }
        self.again();
    }
    pub fn tick(&self, moved: bool, page: &View, bar: &View) {
        let now = Instant::now();
        if moved || self.since.get().is_none() { self.since.set(Some(now)); }
        let on = self.since.get().is_some_and(|s| now - s >= QUIET);
        if self.told.replace(Some(on)) == Some(on) { return; }
        let code = CODE.replace("ON", if on { "true" } else { "false" });
        page.run(&code);
        bar.run(&code);
        for (_, f) in self.frames.borrow().iter() {
            unsafe { let _ = f.ExecuteScript(&HSTRING::from(code.as_str()), &ExecuteScriptCompletedHandler::create(Box::new(|_, _| Ok(())))); }
        }
    }
}
