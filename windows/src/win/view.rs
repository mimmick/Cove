//! One web page area, made with the WebView2 engine that Windows keeps up to date.
use std::cell::RefCell;
use std::collections::HashMap;
use std::path::Path;
use std::rc::Rc;
use webview2_com::Microsoft::Web::WebView2::Win32::*;
use webview2_com::*;
use windows::core::{implement, Interface, Result, BSTR, GUID, HSTRING, PCWSTR, PWSTR};
use windows::Win32::Foundation::{DISP_E_MEMBERNOTFOUND, DISP_E_UNKNOWNNAME, E_NOTIMPL, E_POINTER, HWND, RECT};
use windows::Win32::System::Com::{IDispatch, IDispatch_Impl, ITypeInfo, DISPATCH_FLAGS, DISPATCH_METHOD, DISPPARAMS, EXCEPINFO};
use windows::Win32::System::Variant::VARIANT;
use windows::Win32::UI::Shell::SHCreateMemStream;

/// Reads a text that the engine hands over.
pub fn taken(read: impl FnOnce(*mut PWSTR) -> Result<()>) -> String {
    let mut text = PWSTR::null();
    match read(&mut text) {
        Ok(()) => take_pwstr(text),
        Err(_) => String::new(),
    }
}

type Ask = Rc<dyn Fn(&str, &str) -> String>;
/// The one object that Cove's own scripts can call and wait for: ask(name, text) gives text.
#[implement(IDispatch)]
struct Host(Ask);
impl IDispatch_Impl for Host_Impl {
    fn GetTypeInfoCount(&self) -> Result<u32> {
        Ok(0)
    }
    fn GetTypeInfo(&self, _: u32, _: u32) -> Result<ITypeInfo> {
        Err(E_NOTIMPL.into())
    }
    fn GetIDsOfNames(&self, _: *const GUID, names: *const PCWSTR, count: u32, _: u32, ids: *mut i32) -> Result<()> {
        if count == 0 || names.is_null() || ids.is_null() {
            return Err(E_POINTER.into());
        }
        unsafe {
            if (*names).to_string().is_ok_and(|n| n == "ask") {
                *ids = 1;
                return Ok(());
            }
            *ids = -1;
        }
        Err(DISP_E_UNKNOWNNAME.into())
    }
    fn Invoke(&self, id: i32, _: *const GUID, _: u32, flags: DISPATCH_FLAGS, given: *const DISPPARAMS, result: *mut VARIANT, _: *mut EXCEPINFO, _: *mut u32) -> Result<()> {
        if id != 1 || !flags.contains(DISPATCH_METHOD) || given.is_null() {
            return Err(DISP_E_MEMBERNOTFOUND.into());
        }
        // Arguments come last to first.
        let args = unsafe { std::slice::from_raw_parts((*given).rgvarg, (*given).cArgs as usize) };
        let word = |i: usize| args.len().checked_sub(i + 1).map(|at| BSTR::try_from(&args[at]).map(|b| b.to_string()).unwrap_or_default()).unwrap_or_default();
        let answer = (self.0)(&word(0), &word(1));
        if !result.is_null() {
            unsafe { result.write(VARIANT::from(BSTR::from(answer))) };
        }
        Ok(())
    }
}

pub enum Answer {
    /// Let the request go on to the internet.
    Pass,
    Reply { status: i32, headers: String, body: Vec<u8> },
    /// The answer comes later, through `finish` with this number.
    Later(u64),
}
impl Answer {
    pub fn file(kind: &str, body: impl Into<Vec<u8>>) -> Answer {
        Answer::Reply { status: 200, headers: format!("Content-Type: {kind}\r\nCache-Control: no-store"), body: body.into() }
    }
    pub fn none() -> Answer {
        Answer::Reply { status: 404, headers: "Content-Type: text/plain".into(), body: Vec::new() }
    }
}
pub struct Request {
    pub url: String,
    pub kind: COREWEBVIEW2_WEB_RESOURCE_CONTEXT,
    pub args: ICoreWebView2WebResourceRequestedEventArgs,
}
impl Request {
    pub fn header(&self, name: &str) -> Option<String> {
        unsafe {
            let all = self.args.Request().ok()?.Headers().ok()?;
            let text = taken(|t| all.GetHeader(&HSTRING::from(name), t));
            (!text.is_empty()).then_some(text)
        }
    }
}
type Waiting = (ICoreWebView2Environment, ICoreWebView2WebResourceRequestedEventArgs, ICoreWebView2Deferral);
thread_local! { static WAITING: RefCell<HashMap<u64, Waiting>> = RefCell::new(HashMap::new()); }

fn answer(env: &ICoreWebView2Environment, args: &ICoreWebView2WebResourceRequestedEventArgs, a: Answer) -> Result<()> {
    unsafe {
        match a {
            Answer::Pass => {}
            Answer::Reply { status, headers, body } => {
                let stream = SHCreateMemStream(Some(&body));
                let reason = if status == 200 { "OK" } else { "Blocked" };
                args.SetResponse(&env.CreateWebResourceResponse(stream.as_ref(), status, &HSTRING::from(reason), &HSTRING::from(headers))?)?;
            }
            Answer::Later(id) => {
                let wait = args.GetDeferral()?;
                WAITING.with(|w| w.borrow_mut().insert(id, (env.clone(), args.clone(), wait)));
            }
        }
    }
    Ok(())
}
/// Answers a request that was put off.
pub fn finish(id: u64, a: Answer) {
    if let Some((env, args, wait)) = WAITING.with(|w| w.borrow_mut().remove(&id)) {
        let _ = answer(&env, &args, a);
        unsafe { let _ = wait.Complete(); }
    }
}

/// `port` is where a test can look into this app's pages, when a test asked for it.
pub fn environment(folder: &Path, port: u16) -> Result<ICoreWebView2Environment> {
    let folder = HSTRING::from(folder.as_os_str());
    let options = CoreWebView2EnvironmentOptions::default();
    let test = if std::env::var_os("COVE_TEST").is_some() { format!(" --remote-debugging-port={port}") } else { String::new() };
    // A page's sound waits for a press, as in other browsers.
    unsafe { options.set_additional_browser_arguments(format!("--autoplay-policy=document-user-activation-required{test}")) };
    let options: ICoreWebView2EnvironmentOptions = options.into();
    let (send, get) = std::sync::mpsc::channel::<Result<ICoreWebView2Environment>>();
    CreateCoreWebView2EnvironmentCompletedHandler::wait_for_async_operation(
        Box::new(move |done| unsafe { CreateCoreWebView2EnvironmentWithOptions(PCWSTR::null(), &folder, &options, &done).map_err(webview2_com::Error::WindowsError) }),
        Box::new(move |result, env| {
            result?;
            let _ = send.send(env.ok_or_else(|| E_POINTER.into()));
            Ok(())
        }),
    )
    .map_err(|e| match e { webview2_com::Error::WindowsError(e) => e, _ => E_POINTER.into() })?;
    get.try_recv().unwrap_or_else(|_| Err(E_POINTER.into()))
}

#[derive(Clone)]
pub struct View {
    pub env: ICoreWebView2Environment,
    pub area: ICoreWebView2Controller,
    pub web: ICoreWebView2,
}
impl View {
    /// `back` is 0xRRGGBB, shown before a page has a color of its own.
    pub fn new(env: &ICoreWebView2Environment, window: HWND, back: u32) -> Result<View> {
        let (send, get) = std::sync::mpsc::channel::<Result<ICoreWebView2Controller>>();
        let from = env.clone();
        CreateCoreWebView2ControllerCompletedHandler::wait_for_async_operation(
            Box::new(move |done| unsafe { from.CreateCoreWebView2Controller(window, &done).map_err(webview2_com::Error::WindowsError) }),
            Box::new(move |result, area| {
                result?;
                let _ = send.send(area.ok_or_else(|| E_POINTER.into()));
                Ok(())
            }),
        )
        .map_err(|e| match e { webview2_com::Error::WindowsError(e) => e, _ => E_POINTER.into() })?;
        let area: ICoreWebView2Controller = get.try_recv().unwrap_or_else(|_| Err(E_POINTER.into()))?;
        unsafe {
            let web = area.CoreWebView2()?;
            if let Ok(c) = area.cast::<ICoreWebView2Controller2>() {
                let [_, r, g, b] = back.to_be_bytes();
                let _ = c.SetDefaultBackgroundColor(COREWEBVIEW2_COLOR { A: 255, R: r, G: g, B: b });
            }
            let s = web.Settings()?;
            s.SetIsStatusBarEnabled(false)?;
            Ok(View { env: env.clone(), area, web })
        }
    }
    /// For Cove's own screens, which are an app and not a web page.
    pub fn plain(&self) -> Result<()> {
        unsafe {
            let s = self.web.Settings()?;
            s.SetAreDefaultContextMenusEnabled(false)?;
            s.SetIsZoomControlEnabled(false)?;
            s.SetIsBuiltInErrorPageEnabled(false)?;
            s.SetAreDevToolsEnabled(std::env::var_os("COVE_TEST").is_some())?;
            if let Ok(s) = s.cast::<ICoreWebView2Settings3>() {
                s.SetAreBrowserAcceleratorKeysEnabled(false)?;
            }
            if let Ok(s) = s.cast::<ICoreWebView2Settings5>() {
                s.SetIsPinchZoomEnabled(false)?;
            }
            if let Ok(s) = s.cast::<ICoreWebView2Settings6>() {
                s.SetIsSwipeNavigationEnabled(false)?;
            }
        }
        Ok(())
    }
    pub fn place(&self, r: RECT) {
        unsafe { let _ = self.area.SetBounds(r); }
    }
    pub fn visible(&self, on: bool) {
        unsafe { let _ = self.area.SetIsVisible(on); }
    }
    pub fn focus(&self) {
        unsafe { let _ = self.area.MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC); }
    }
    pub fn go(&self, url: &str) {
        unsafe { let _ = self.web.Navigate(&HSTRING::from(url)); }
    }
    pub fn run(&self, code: &str) {
        unsafe { let _ = self.web.ExecuteScript(&HSTRING::from(code), &ExecuteScriptCompletedHandler::create(Box::new(|_, _| Ok(())))); }
    }
    /// Asks the engine itself, for input that a page can trust.
    pub fn call(&self, method: &str, args: &serde_json::Value) {
        unsafe {
            let _ = self.web.CallDevToolsProtocolMethod(&HSTRING::from(method), &HSTRING::from(args.to_string()),
                &CallDevToolsProtocolMethodCompletedHandler::create(Box::new(|_, _| Ok(()))));
        }
    }
    pub fn at(&self) -> String {
        taken(|t| unsafe { self.web.Source(t) })
    }
    /// Runs before anything else in every page and frame.
    pub fn script(&self, code: &str) -> Result<()> {
        unsafe { self.web.AddScriptToExecuteOnDocumentCreated(&HSTRING::from(code), &AddScriptToExecuteOnDocumentCreatedCompletedHandler::create(Box::new(|_, _| Ok(())))) }
    }
    fn host(ask: Ask) -> VARIANT {
        VARIANT::from(IDispatch::from(Host(ask)))
    }
    /// Gives this page's scripts chrome.webview.hostObjects.sync.NAME.ask(name, text).
    pub fn share(&self, name: &str, ask: Ask) -> Result<()> {
        unsafe { self.web.AddHostObjectToScript(&HSTRING::from(name), &mut View::host(ask)) }
    }
    pub fn share_frame(frame: &ICoreWebView2Frame, name: &str, ask: Ask) -> Result<()> {
        let all = HSTRING::from("*");
        unsafe { frame.AddHostObjectToScriptWithOrigins(&HSTRING::from(name), &mut View::host(ask), 1, &PCWSTR(all.as_ptr())) }
    }
    /// Decides about every request of the page, its frames and its workers.
    pub fn serve(&self, decide: impl Fn(&Request) -> Answer + 'static) -> Result<()> {
        unsafe {
            let every = HSTRING::from("*");
            match self.web.cast::<ICoreWebView2_22>() {
                Ok(w) => w.AddWebResourceRequestedFilterWithRequestSourceKinds(&every, COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL)?,
                Err(_) => self.web.AddWebResourceRequestedFilter(&every, COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL)?,
            }
            let env = self.env.clone();
            let mut token = 0;
            self.web.add_WebResourceRequested(&WebResourceRequestedEventHandler::create(Box::new(move |_, args| {
                let Some(args) = args else { return Ok(()) };
                let request = args.Request()?;
                let url = taken(|t| request.Uri(t));
                let mut kind = COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL;
                args.ResourceContext(&mut kind)?;
                let r = Request { url, kind, args };
                let a = decide(&r);
                answer(&env, &r.args, a)
            })), &mut token)
        }
    }
    pub fn close(&self) {
        unsafe { let _ = self.area.Close(); }
    }
}
