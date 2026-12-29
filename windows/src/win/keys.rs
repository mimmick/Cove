//! The on-screen keyboard for controllers. Its keys are in keys.js. This finds the text field in a web page and types there.
use super::*;
use webview2_com::Microsoft::Web::WebView2::Win32::ICoreWebView2Frame2;

/// Describes the field that has the focus, or gives null. After a press, a field that was open before only counts when the press was on it.
const FIELD: &str = "(()=>{let e=document.activeElement;while(e?.shadowRoot?.activeElement)e=e.shadowRoot.activeElement;if(!e||!document.hasFocus())return null;\
const t=e.tagName==='INPUT'?e.type:e.tagName==='TEXTAREA'||e.isContentEditable?'area':'';\
if(!['text','search','url','email','password','tel','number','area'].includes(t)||e.readOnly||e.disabled)return null;\
if(PRESSED){if(window[Symbol.for('cove.field')]===e&&!e.matches(':hover'))return null;e.scrollIntoView({block:'center'})}\
const v=[...String(e.value??e.textContent)].slice(0,2000);let c=null;try{c=e.selectionStart}catch(_){}\
return{kind:t,label:(e.getAttribute('aria-label')||e.placeholder||'').slice(0,80),value:t==='password'?'•'.repeat(v.length):v.join(''),caret:c}})()";
/// Remembers the field that has the focus before a press.
const BEFORE: &str = "(()=>{let e=document.activeElement;while(e?.shadowRoot?.activeElement)e=e.shadowRoot.activeElement;Object.defineProperty(window,Symbol.for('cove.field'),{value:e,configurable:true})})()";

#[derive(Default)]
pub struct Typing {
    /// Height of the keyboard while it is open.
    pub height: Cell<f64>,
    /// It types into the web page.
    page: Cell<bool>,
    sony: Cell<bool>,
    /// When to look for a field, and whether that is because of a press.
    looks: RefCell<Vec<(Instant, bool)>>,
}
impl Typing {
    pub fn open(&self) -> bool { self.height.get() > 0.0 }
    pub fn in_page(&self) -> bool { self.page.get() }
}
impl Player {
    pub fn before_press(&self) {
        self.page.focus();
        self.page.run(BEFORE);
        self.rest.each(|f| unsafe { let _ = f.ExecuteScript(&HSTRING::from(BEFORE), &ExecuteScriptCompletedHandler::create(Box::new(|_, _| Ok(())))); });
    }
    /// A controller pressed something in the page. A field can take a moment to appear.
    pub fn look_for_field(&self, sony: bool) {
        self.typing.sony.set(sony);
        let now = Instant::now();
        *self.typing.looks.borrow_mut() = [120, 450, 1000].map(|n| (now + Duration::from_millis(n), true)).into();
    }
    pub fn keys_due(&self) {
        let now = Instant::now();
        let due: Vec<bool> = {
            let mut all = self.typing.looks.borrow_mut();
            let due = all.iter().filter(|x| x.0 <= now).map(|x| x.1).collect();
            all.retain(|x| x.0 > now);
            due
        };
        let Some(pressed) = due.last().copied() else { return };
        if pressed == self.typing.open() || self.s.borrow().asking.open { return; }
        let code = HSTRING::from(FIELD.replace("PRESSED", if pressed { "true" } else { "false" }));
        let found = move || ExecuteScriptCompletedHandler::create(Box::new(move |_, text: String| {
            let Ok(field) = serde_json::from_str::<Value>(&text) else { return Ok(()) };
            if field.is_object() { later(move |a| a.field(pressed, field)); }
            Ok(())
        }));
        unsafe {
            let _ = self.page.web.ExecuteScript(&code, &found());
            self.rest.each(|f: &ICoreWebView2Frame2| { let _ = f.ExecuteScript(&code, &found()); });
        }
    }
    fn field(&self, pressed: bool, mut field: Value) {
        if !pressed {
            if self.typing.open() { self.bar.run(&format!("Keys.value({field})")); }
        } else if !self.typing.open() && !self.s.borrow().busy() && window::in_front() {
            field["sony"] = self.typing.sony.get().into();
            self.typing.page.set(true);
            self.typing.looks.borrow_mut().clear();
            self.bar.run(&format!("pageKeys({field})"));
        }
    }
    /// The keyboard opened with a height, or closed with 0.
    pub fn keys_size(&self, height: f64, page: bool) {
        self.typing.height.set(height.clamp(0.0, 1000.0));
        self.typing.page.set(page);
        let busy = self.typing.open() || self.nav.get() || self.s.borrow().busy();
        pad::POINTER.store(!busy, Ordering::Relaxed);
        self.cursor.borrow().hide();
        self.strip.hide();
        self.layout();
        if page || !busy { self.page.focus() } else { self.bar.focus() }
    }
    pub fn keys_drop(&self) {
        if self.typing.open() { self.bar.run("Keys.cancel()"); }
    }
    /// Sends a key to the field in the page, also when it is in a frame.
    pub fn type_key(&self, m: &Value) {
        if !self.typing.page.get() { return; }
        self.page.focus();
        let send = |v: Value| self.page.call("Input.dispatchKeyEvent", &v);
        let press = |key: &str, vk: i64, text: Option<&str>| {
            let mut v = json!({"type": if text.is_some() { "keyDown" } else { "rawKeyDown" }, "key": key, "windowsVirtualKeyCode": vk, "nativeVirtualKeyCode": vk});
            if let Some(t) = text { v["text"] = t.into(); v["unmodifiedText"] = t.into(); } else { v["code"] = key.into(); }
            send(v);
            send(json!({"type": "keyUp", "key": key, "windowsVirtualKeyCode": vk, "nativeVirtualKeyCode": vk}));
        };
        match m["key"].as_str() {
            Some("Backspace") => press("Backspace", 8, None),
            Some("ArrowLeft") => press("ArrowLeft", 37, None),
            Some("ArrowRight") => press("ArrowRight", 39, None),
            Some("Enter") => press("Enter", 13, Some("\r")),
            Some("Clear") => {
                send(json!({"type": "rawKeyDown", "key": "a", "code": "KeyA", "windowsVirtualKeyCode": 65, "modifiers": 2, "commands": ["selectAll"]}));
                send(json!({"type": "keyUp", "key": "a", "code": "KeyA", "windowsVirtualKeyCode": 65}));
                press("Backspace", 8, None);
            }
            _ => for c in m["text"].as_str().unwrap_or("").chars().take(16) {
                let vk = if c.is_ascii_alphanumeric() || c == ' ' { i64::from(c.to_ascii_uppercase() as u32) } else { 0 };
                press(&c.to_string(), vk, Some(&c.to_string()));
            },
        }
        self.typing.looks.borrow_mut().push((Instant::now() + Duration::from_millis(50), false));
    }
}
