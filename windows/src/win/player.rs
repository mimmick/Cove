//! Cove Player: a bar with Cove's controls above a web page.
use super::shield::{Shield, GO};
use super::view::{environment, taken, Answer, View};
use super::{data, js, link, mime, now, pad, prefs::Prefs, release_notes, store, text, token, update, window};
use crate::viewing::Viewing;
use crate::{address, release, STORE, VERSION};
use serde_json::{json, Value};
use std::cell::{Cell, RefCell};
use std::collections::HashMap;
use std::rc::Rc;
use std::sync::atomic::Ordering;
use std::sync::Arc;
use std::time::{Duration, Instant};
use webview2_com::Microsoft::Web::WebView2::Win32::*;
use webview2_com::*;
use windows::core::{Interface, Result, BOOL, HSTRING};
use windows::Win32::Foundation::{HWND, RECT};

#[path = "ask.rs"]
mod ask;
#[path = "draw.rs"]
mod draw;
#[path = "strip.rs"]
mod strip;
#[path = "rest.rs"]
mod rest;
#[path = "night.rs"]
mod night;
#[path = "keys.rs"]
mod keys;

/// Cove's own start page and controls.
const OWN: &str = "https://cove.invalid/";
const START: &str = "https://cove.invalid/start.html";
/// The version from GitHub opens FMHY at first, as on TVs. The Store version has no homepage of its own, like the one for Google Play.
const HOMEPAGE: &str = if STORE { "" } else { "https://fmhy.net/" };
/// Height of the bar.
const BAR: f64 = 58.0;

#[derive(Clone)]
enum Place {
    Page,
    Frame(ICoreWebView2Frame),
}
struct Line {
    name: String,
    place: Place,
}
#[derive(Default)]
struct Clock {
    position: f64,
    duration: f64,
    rate: f64,
    since: Option<Instant>,
}
impl Clock {
    fn now(&self) -> f64 {
        let p = self.position + self.since.map_or(0.0, |s| s.elapsed().as_secs_f64() * self.rate);
        if self.duration > 0.0 { p.min(self.duration) } else { p }
    }
}
#[derive(Default)]
struct State {
    url: String,
    /// The page that requests belong to, known before the page itself reports it.
    top: String,
    title: String,
    warned: String,
    active: bool,
    video_full: bool,
    panel: f64,
    lines: HashMap<String, Line>,
    video: Option<String>,
    playing: bool,
    played: bool,
    clock: Clock,
    viewing: Viewing,
    /// Set when Cove opened this page for a title in My List.
    visit: Option<String>,
    shortcut: Option<(String, String)>,
    source: Option<(String, String)>,
    season: i64,
    episode: i64,
    counts: Value,
    manual: bool,
    /// The place that Cove already heard, while this visit goes on.
    told: (i64, i64),
    began: Option<Instant>,
    asking: ask::Asking,
}
impl State {
    /// Cove's own controls have something open.
    fn busy(&self) -> bool { self.panel > 0.0 || self.asking.open }
}
struct Player {
    bar_host: HWND,
    nav: Cell<bool>,
    expanded: Cell<bool>,
    mouse_interval: Cell<u32>,
    last_mouse: Cell<Option<(i32,i32)>>,
    /// A controller was used last, and whether it is Sony's.
    by_pad: Cell<Option<bool>>,
    updating: Cell<bool>,
    /// The controls show what a controller selected.
    lit: Cell<bool>,
    rest: rest::Rest,
    night: night::Night,
    typing: keys::Typing,
    strip: strip::Strip,
    cursor: RefCell<super::cursor::Cursor>,
    window: HWND,
    page: View,
    bar: View,
    shield: Arc<Shield>,
    saved: Arc<Prefs>,
    secret: String,
    s: RefCell<State>,
    ready: Cell<bool>,
    waiting: RefCell<Option<Value>>,
}
thread_local! { static APP: RefCell<Option<Rc<Player>>> = const { RefCell::new(None) }; }
fn app() -> Option<Rc<Player>> {
    APP.with(|a| a.borrow().clone())
}
fn later(job: impl FnOnce(&Rc<Player>) + Send + 'static) {
    window::post(move || if let Some(a) = app() { job(&a) });
}

// The mouse may be above an embedded frame or a fullscreen video, neither of
// which needs to run a page script to reveal trusted browser controls.
unsafe extern "system" fn tick(hwnd: HWND, _: u32, _: usize, _: u32) {
    use windows::Win32::Foundation::POINT;
    use windows::Win32::Graphics::Gdi::ScreenToClient;
    use windows::Win32::UI::WindowsAndMessaging::GetCursorPos;
    let Some(a) = app() else { return };
    a.ask_due();
    a.keys_due();
    a.night.update(false);
    if !window::in_front() { a.watch_mouse(200); return; }
    let mut p = POINT::default();
    if GetCursorPos(&mut p).is_ok() && ScreenToClient(hwnd,&mut p).as_bool() {
        let moved = a.last_mouse.replace(Some((p.x,p.y))) != Some((p.x,p.y));
        if moved { a.by_pad.set(None); a.unlit(); a.edge(p.x,p.y); }
        a.rest.tick(moved, &a.page, &a.bar);
    }
    a.strip_tick();
    a.watch_mouse(if window::is_full() && !a.rest.resting() { 16 } else { 60 });
}
impl Player {
    // Keep polling for fullscreen edges over embedded content, but slow
    // down after the pointer hides. Background timers still serve prompts.
    fn watch_mouse(&self, ms: u32) {
        use windows::Win32::UI::WindowsAndMessaging::SetTimer;
        if self.mouse_interval.get() != ms &&
            unsafe { SetTimer(Some(self.window), 43, ms, Some(tick)) } != 0 {
            self.mouse_interval.set(ms);
        }
    }
    // Fullscreen keeps the document at the screen size. Only the controls' WebView
    // changes bounds, so opening the toolbar never resizes the video.
    fn layout(&self) {
        let r = window::size(self.window);
        let (panel, question) = { let s = self.s.borrow(); (s.panel, s.asking.height) };
        let scale = window::scale(self.window);
        let full = window::is_full();
        let mut bar = RECT { bottom: (((BAR + panel) * scale) as i32).min(r.bottom), ..r };
        self.page.place(RECT { top: if full { 0 } else { bar.bottom }, ..r });
        let mut top = 0;
        if question > 0.0 {
            // A question sits in the middle of the page, above the video.
            let width = ((f64::from(r.right) / scale * 0.9).min(580.0).floor() * scale).round() as i32;
            let height = ((question * scale).round() as i32).min(r.bottom);
            top = (r.bottom - height) / 2;
            bar = RECT { left: (r.right - width) / 2, right: (r.right + width) / 2, bottom: height, ..r };
        }
        let keys = self.typing.height.get();
        if keys > 0.0 {
            // The keyboard lies along the bottom.
            let width = ((1000.0 * scale) as i32).min(r.right);
            let height = ((keys * scale).round() as i32).min(r.bottom);
            top = r.bottom - height;
            bar = RECT { left: (r.right - width) / 2, right: (r.right + width) / 2, bottom: height, ..r };
        }
        let show = keys > 0.0 || question > 0.0 || !full || panel > 0.0 || self.expanded.get();
        // WebView2 can raise its own child windows when focus changes. Keep
        // their parents separate so the page cannot cover the trusted controls.
        let width = bar.right - bar.left;
        unsafe {
            use windows::Win32::UI::WindowsAndMessaging::*;
            let _ = SetWindowPos(self.bar_host, Some(HWND_TOP), bar.left, top, width, bar.bottom,
                SWP_NOACTIVATE | if show { SWP_SHOWWINDOW } else { SWP_HIDEWINDOW });
        }
        self.bar.place(RECT { left: 0, right: width, ..bar });
        self.bar.visible(show);
        self.bar.run(&format!("setOverlay({full},{show})"));
        self.night.update(true);
    }
    fn reveal(&self) {
        if window::is_full() && !self.expanded.replace(true) {
            self.strip.hide();
            self.layout();
        }
    }
    fn say(&self, words: &str) {
        self.bar.run(&format!("say({})", js(words)));
    }
    /// Tells the bar what to show.
    fn paint(&self) {
        let s = self.s.borrow();
        let web = &self.page.web;
        let can = |f: &dyn Fn(*mut BOOL) -> Result<()>| { let mut b = BOOL(0); f(&mut b).is_ok() && b.as_bool() };
        let own = s.url.starts_with(OWN);
        let state = json!({
            "url": if own { "" } else { &s.url }, "edit": if own { String::new() } else { address::editable(&s.url) },
            "title": if own { "" } else { &s.title },
            "back": can(&|b| unsafe { web.CanGoBack(b) }), "forward": can(&|b| unsafe { web.CanGoForward(b) }),
            "shortcut": s.shortcut.as_ref().map(|x| &x.1), "source": s.source.is_some(),
            "blocker": if !self.shield.usable() { "Check" } else if !self.shield.on() { "Off" } else if self.shield.open(&s.url) { "Off here" } else { "On" },
            "playing": s.playing, "position": s.clock.now(), "rate": if s.clock.since.is_some() { s.clock.rate } else { 0.0 }, "duration": s.clock.duration,
            "season": s.detected().0, "episode": s.detected().1, "counts": s.counts, "tracked": s.visit.is_some() && s.season > 0, "media": s.source.is_none() && s.clock.duration > 0.0,
        });
        drop(s);
        self.bar.run(&format!("paint({state})"));
    }
    fn homepage(&self) -> String {
        if self.saved.flag("blank", HOMEPAGE.is_empty()) { return String::new(); }
        self.saved.text("homepage", HOMEPAGE)
    }
    fn go(&self, url: &str) {
        self.s.borrow_mut().active = true;
        self.page.go(url);
        self.page.focus();
    }
    fn home(&self) {
        let to = { let s = self.s.borrow(); s.source.as_ref().map(|x| x.1.clone()).filter(|x| !x.is_empty()).or(s.shortcut.as_ref().map(|x| x.0.clone())) };
        let to = to.unwrap_or_else(|| self.homepage());
        self.go(if to.is_empty() { START } else { &to });
    }
    /// Tells Cove what was watched. The titles stay on this PC.
    fn report(&self, leaving: bool) {
        let t = Instant::now();
        self.save_late();
        let (playback, visit) = {
            let mut s = self.s.borrow_mut();
            let position = s.clock.now();
            let duration = s.clock.duration;
            s.note();
            // A title whose place was set by hand needs no guess from what the page calls it.
            let playback = if s.manual || s.source.is_some() || s.asking.declined || s.asking.quiet { None } else { s.viewing.report(t) };
            if s.playing && !leaving { s.viewing.play(t); }
            // Going back to Cove with this window still open must not lose a known place.
            let place = (s.season, s.episode);
            let going = !leaving && s.manual && s.answer().is_null() && s.asking.steps == 0 && s.told != place;
            if going { s.told = place; }
            let visit = if leaving { s.visit.take() } else if going { s.visit.clone() } else { None };
            let watched = s.viewing.watched(t).as_millis() as i64;
            let known = s.played && duration > 0.0;
            let elapsed = if known { ((position * 1000.0) as i64).max(1) } else if watched > 0 { watched } else { s.began.map_or(0, |b| b.elapsed().as_millis() as i64) };
            let visit = visit.map(|v| json!({"op": "visit", "visit": v, "elapsed": elapsed, "timedPlayback": known || watched > 0,
                "manualS": if s.manual { s.season } else { 0 }, "manualE": if s.manual { s.episode } else { 0 },
                "steps": s.asking.steps, "declined": s.asking.declined, "answer": if going { Value::Null } else { s.answer() }, "going": going}));
            (playback, visit)
        };
        for m in [playback, visit].into_iter().flatten() {
            link::send(link::HOME, &m);
        }
    }
    /// A request from Cove, or from starting this app again.
    fn asked(&self, m: Value) {
        if !self.ready.get() {
            *self.waiting.borrow_mut() = Some(m);
            return;
        }
        window::show(self.window);
        if m["op"] != "front" { self.ask_drop(); }
        let url = m["url"].as_str().filter(|u| address::web(u)).map(str::to_owned);
        match m["op"].as_str() {
            Some("open") => {
                let Some(url) = url else { return };
                self.report(true);
                let mut s = self.s.borrow_mut();
                *s = State { url: s.url.clone(), top: s.top.clone(), panel: s.panel, began: Some(Instant::now()), ..State::default() };
                let label = m["label"].as_str().unwrap_or("").trim();
                s.shortcut = Some((url.clone(), if label.is_empty() { address::host(&url) } else { label.chars().take(256).collect() }));
                s.visit = m["visit"].as_str().filter(|v| v.len() == 32 && v.bytes().all(|b| b.is_ascii_hexdigit())).map(str::to_owned);
                s.season = m["season"].as_i64().unwrap_or(0).clamp(0, 999);
                s.episode = m["episode"].as_i64().unwrap_or(0).clamp(0, 9999);
                s.counts = m["counts"].clone();
                drop(s);
                self.follow(&m["clues"]);
                self.go(&url);
            }
            Some("source") => {
                let Some(id) = m["id"].as_str().filter(|i| crate::catalog::valid(i)) else { return };
                self.report(true);
                let mut s = self.s.borrow_mut();
                *s = State { panel: s.panel, source: Some((id.into(), url.unwrap_or_default())), ..State::default() };
                drop(s);
                self.home();
            }
            Some("front") => {}
            _ => {
                let plain = { let s = self.s.borrow(); s.shortcut.is_none() && s.source.is_none() };
                if !plain {
                    self.report(true);
                    let mut s = self.s.borrow_mut();
                    *s = State { panel: s.panel, ..State::default() };
                    drop(s);
                    self.home();
                }
            }
        }
        self.paint();
    }
    fn send(&self, id: &str, m: Value) {
        let place = self.s.borrow().lines.get(id).map(|l| l.place.clone());
        let words = HSTRING::from(json!({"id": id, "m": m}).to_string());
        unsafe {
            let _ = match place {
                Some(Place::Page) => self.page.web.PostWebMessageAsString(&words),
                Some(Place::Frame(f)) => f.cast::<ICoreWebView2Frame2>().and_then(|f| f.PostWebMessageAsString(&words)),
                None => Ok(()),
            };
        }
    }
    /// Play, pause and skip for controllers. False when nothing here can answer.
    fn media(&self, op: &str, by: i32) -> bool {
        let id = self.s.borrow().video.clone();
        if let Some(id) = &id { self.send(id, json!({"op": op, "by": by})); }
        id.is_some()
    }
    fn silent(&self) {
        let mut s = self.s.borrow_mut();
        let t = Instant::now();
        s.note();
        s.clock.position = s.clock.now();
        s.clock.since = None;
        s.playing = false;
        s.video = None;
        let (p, d) = (s.clock.position, s.clock.duration);
        if d > 0.0 { s.viewing.progress(p, d); }
        s.viewing.pause(t);
    }
    /// A message from one of Cove's scripts in a page or frame.
    fn heard(&self, words: &str, place: Place) {
        let Some(m) = words.strip_prefix(self.secret.as_str()).and_then(|w| serde_json::from_str::<Value>(w).ok()) else { return };
        let Some(id) = m["id"].as_str().map(str::to_owned) else { return };
        if let Some(name) = m["name"].as_str() {
            let main = matches!(place, Place::Page);
            if !(name == "coveplayer" && main || name == "covemedia" || name == "covesession") || self.s.borrow().lines.contains_key(&id) {
                return;
            }
            if name == "coveplayer" {
                // Every page opens this line first, so whatever is still open belongs to the page before it.
                self.s.borrow_mut().lines.clear();
                self.silent();
            }
            self.s.borrow_mut().lines.insert(id.clone(), Line { name: name.into(), place });
            self.rest.again();
            if name == "coveplayer" {
                let site = address::host(m["url"].as_str().unwrap_or(""));
                let lite = self.saved.flag(&format!("lite.{site}"), true);
                self.send(&id, json!({"op": if lite { "lite" } else { "off" }}));
            }
            return;
        }
        let Some(name) = self.s.borrow().lines.get(&id).map(|l| l.name.clone()) else { return };
        if m["bye"] == true {
            self.s.borrow_mut().lines.remove(&id);
            if self.s.borrow().video.as_ref() == Some(&id) {
                self.silent();
                self.paint();
            }
            return;
        }
        let m = &m["m"];
        if m["clues"].is_array() {
            let video = self.s.borrow().video.as_ref() == Some(&id);
            if name == "coveplayer" || name == "covemedia" && video { self.clues(&m["clues"]); }
            return;
        }
        match name.as_str() {
            "covesession" => {
                let mut s = self.s.borrow_mut();
                let t = Instant::now();
                s.note();
                s.viewing.named(m["title"].as_str().unwrap_or(""), m["album"].as_str().unwrap_or(""), t);
                s.changed();
                drop(s);
                self.paint();
            }
            "covemedia" => {
                if m["end"] == true {
                    if self.s.borrow().video.as_ref() == Some(&id) { self.silent(); }
                } else {
                    let number = |k: &str| m[k].as_f64().unwrap_or(-1.0);
                    let (p, d) = (number("p"), number("d"));
                    let (play, run) = (m["play"] == true, m["run"] == true);
                    if !(p >= 0.0 && (90.0..=172_800.0).contains(&d)) { return; }
                    let mut s = self.s.borrow_mut();
                    if s.video.as_ref() != Some(&id) {
                        // A shorter clip never replaces the main video, and a paused one waits its turn.
                        if s.video.is_some() && (!play || s.playing && s.clock.duration > d) || s.video.is_none() && !play && p <= 0.0 { return; }
                        s.video = Some(id);
                    }
                    let t = Instant::now();
                    s.played_at(Clock { position: p, duration: d, rate: m["r"].as_f64().unwrap_or(1.0), since: run.then_some(t) });
                    let started = play && !s.playing;
                    s.playing = play;
                    s.played |= play;
                    if play { s.viewing.play(t) } else { s.viewing.pause(t) }
                    if started { s.changed(); }
                }
                self.paint();
            }
            _ => {}
        }
    }
    fn full(&self, on: bool) {
        self.expanded.set(false);
        self.nav.set(false);
        pad::POINTER.store(!self.s.borrow().busy(),Ordering::Relaxed);
        window::full(self.window, on);
        self.watch_mouse(if on { 16 } else { 60 });
        self.layout();
        // As on TVs, the video starts without anything over it.
        self.strip.hide();
    }
    fn control(self: &Rc<Self>, name: &str, args: &Value) -> Value {
        let word = |i: usize| args[i].as_str().unwrap_or("").to_owned();
        let here = self.s.borrow().url.clone();
        let mut out = Value::Null;
        match name {
            "keys" => self.keys_size(args[0].as_f64().unwrap_or(0.0), args[1] == true),
            "type" => self.type_key(&args[0]),
            // Ignore stale timers: re-laying out or refocusing an already hidden bar can wake video controls.
            "tuck" if window::is_full() && self.expanded.get() && !self.s.borrow().busy() && !self.typing.open() => {
                self.nav.set(false);
                pad::POINTER.store(true, Ordering::Relaxed);
                self.expanded.set(false);
                self.layout();
                self.page.focus();
            }
            "testArrow" if std::env::var_os("COVE_TEST").is_some() => {
                let action = word(0);
                later(move |a| {
                    use gilrs::Button::*;
                    use pad::Press::*;
                    match action.as_str() {
                        "hover" => {
                            let x = window::size(a.window).right / 4;
                            a.cursor.borrow_mut().position = Some((x,4));
                            a.pad(Motion(0,0,0),false);
                        }
                        "select" => { a.pad(Down(South),false); a.pad(Up(South),false); }
                        "mouseOpen" => { a.reveal(); a.bar.focus(); }
                        "left" => a.pad(Arrow(21),false),
                        "back" => a.pad(Down(East),false),
                        _ => {}
                    }
                });
            }
            "testState" if std::env::var_os("COVE_TEST").is_some() => {
                let r = self.strip.place();
                out = json!({"arrow": self.strip.arrow_left(self.window), "shown": self.strip.arrow_shown(), "hot": self.strip.hot(), "open": self.expanded.get(), "strip": self.strip.words(), "at": [r.left, r.top, r.right, r.bottom],
                    "wide": window::size(self.window).right, "resting": self.rest.resting()});
            }
            "testPad" if std::env::var_os("COVE_TEST").is_some() => {
                let (press, x, y) = (word(0), args[1].as_i64().unwrap_or(0) as i32, args[2].as_i64().unwrap_or(0) as i32);
                later(move |a| {
                    use gilrs::Button::*;
                    use pad::Press::*;
                    match press.as_str() {
                        "at" => { a.cursor.borrow_mut().position = Some((x, y)); a.pad(Down(South), false); a.pad(Up(South), false); }
                        "idleEdge" => {
                            let r = window::size(a.window);
                            a.cursor.borrow_mut().position = Some((r.right - 1, r.bottom - 1));
                            for _ in 0..4 { a.pad(Motion(30,30,0),false); }
                        }
                        "arrow" => a.pad(Arrow(x), false),
                        "a" => { a.pad(Down(South), false); a.pad(Up(South), false); }
                        "b" => a.pad(Down(East), false),
                        "x" => a.pad(Down(West), false),
                        "y" => a.pad(Down(North), false),
                        "start" => a.pad(Down(Start), false),
                        _ => {}
                    }
                });
            }
            "testCursor" if std::env::var_os("COVE_TEST").is_some() => {
                later(|a| {
                    use gilrs::Button::South;
                    use pad::Press::*;
                    for event in [Motion(10,10,0), Down(South), Up(South), Motion(0,0,-120)] {
                        a.pad(event,false);
                    }
                });
            }
            "ready" => {
                self.paint();
                out = json!({"version": VERSION, "store": STORE, "homepage": HOMEPAGE, "uses": self.homepage(), "lite": self.saved.flag("search.lite", true)});
            }
            "panel" => {
                self.s.borrow_mut().panel = args[0].as_f64().unwrap_or(0.0).clamp(0.0, 4000.0);
                pad::POINTER.store(!self.nav.get() && args[0].as_f64().unwrap_or(0.0) == 0.0, Ordering::Relaxed);
                self.layout();
            }
            "front" => out = window::in_front().into(),
            "exit" => window::close(),
            "leaveBar" => {
                self.nav.set(false);
                pad::POINTER.store(!self.s.borrow().busy() && !self.typing.open(),Ordering::Relaxed);
                if window::is_full() && self.expanded.replace(false) { self.layout(); }
                self.page.focus();
                let r = window::size(self.window);
                let y = ((BAR * window::scale(self.window)) as i32 + 24).min(r.bottom.saturating_sub(1));
                let mut cursor = self.cursor.borrow_mut();
                let x = cursor.position.map_or(r.right/2,|p|p.0);
                cursor.position = Some((x,y.saturating_sub(1)));
                cursor.input(&self.page,&self.bar,0,1,0,None,false);
            }
            "leave" => self.page.focus(),
            "go" => match address::resolve(&word(0), self.saved.flag("search.lite", true)) {
                Some(url) => self.go(&url),
                None => self.say("Enter a website or search term"),
            },
            "back" => unsafe { let _ = self.page.web.GoBack(); },
            "forward" => unsafe { let _ = self.page.web.GoForward(); },
            "reload" => unsafe { let _ = self.page.web.Reload(); },
            "home" => self.home(),
            "night" => out = self.night.settings(),
            "nightSet" => { let value = self.night.set(&args[0]); self.saved.set("night", value.clone()); out = value; }
            "full" if self.s.borrow().video_full => self.page.run("document.exitFullscreen()"),
            "full" => self.full(!window::is_full()),
            "lite" => {
                let on = !self.saved.flag("search.lite", true);
                self.saved.set("search.lite", on);
                out = on.into();
            }
            "homepage" => {
                // "" is the start page, "default" the one this version comes with.
                let to = word(0);
                if to.is_empty() {
                    self.saved.set("blank", true);
                } else if to == "default" {
                    self.saved.set("blank", Value::Null);
                    self.saved.set("homepage", Value::Null);
                } else {
                    match address::resolve(&to, true).filter(|u| !u.starts_with(address::LITE)) {
                        Some(u) => {
                            self.saved.set("blank", false);
                            self.saved.set("homepage", u);
                        }
                        None => return false.into(),
                    }
                }
                out = true.into();
            }
            "shield" => out = self.shield.state(&here),
            "shieldOn" => {
                self.saved.set("shield.on", args[0] == true);
                self.applied(if args[0] == true { "Blocking is on" } else { "Blocking is off" });
            }
            "shieldSite" => {
                self.shield.allow(&here, args[0] == true);
                self.applied(if args[0] == true { "Allowing ads on this site" } else { "Blocking ads on this site" });
            }
            "shieldOwn" | "shieldLists" | "shieldUpdate" => {
                if name == "shieldOwn" { self.saved.set("shield.own", word(0)); }
                if name == "shieldLists" {
                    let on: Vec<String> = args[0].as_array().into_iter().flatten().filter_map(|v| v.as_str().map(str::to_owned)).collect();
                    self.shield.choose(&on);
                }
                self.say("Updating the ad blocker…");
                self.shield.update(name != "shieldUpdate", |changed, failed| later(move |a| {
                    if !failed.is_empty() { a.applied(&format!("Could not update {}. Previous copies kept.",failed.join(", "))); return; }
                    a.applied(if changed > 0 { "Lists updated" } else { "Ad blocker is up to date" });
                }));
            }
            "asked" => self.saved.set("shield.asked", true),
            "site" => {
                let site = address::host(&here);
                out = json!({"host": if here.starts_with(OWN) { "" } else { &site }, "lite": self.saved.flag(&format!("lite.{site}"), true)});
            }
            "siteLite" => self.saved.set(&format!("lite.{}", address::host(&here)), args[0] == true),
            "clear" => self.clear(),
            "episode" => {
                let mut s = self.s.borrow_mut();
                s.season = args[0].as_i64().unwrap_or(1).clamp(1, 999);
                s.episode = args[1].as_i64().unwrap_or(1).clamp(1, 9999);
                s.manual = true;
                s.by_hand();
                drop(s);
                self.report(false);
            }
            _ if name.starts_with("ask") && name != "asked" => self.answered(name, args),
            "pin" => {
                if !address::web(&here) || here.starts_with(OWN) {
                    self.say("Open a website first.");
                } else if !tell_cove(&json!({"op": "pin", "url": here, "label": word(0).trim().chars().take(256).collect::<String>()})) {
                    self.say("Install Cove to add website tiles.");
                }
            }
            "source" => {
                let id = self.s.borrow().source.as_ref().map(|x| x.0.clone());
                if !address::web(&here) || here.starts_with(OWN) {
                    self.say("Open a web page first.");
                } else if !tell_cove(&json!({"op": "source", "url": here, "id": id})) {
                    self.say("Install Cove to save a source.");
                }
            }
            "about" => out = release_notes("Cove Player").into(),
            "update" => self.update(),
            "install" => self.install(),
            _ => {}
        }
        out
    }
    fn applied(&self, words: &str) {
        self.say(words);
        self.paint();
        if !self.s.borrow().url.starts_with(OWN) {
            unsafe { let _ = self.page.web.Reload(); }
        }
    }
    fn clear(&self) {
        unsafe {
            let _ = (|| -> Result<()> {
                self.page.web.cast::<ICoreWebView2_13>()?.Profile()?.cast::<ICoreWebView2Profile2>()?.ClearBrowsingData(
                    COREWEBVIEW2_BROWSING_DATA_KINDS_DISK_CACHE | COREWEBVIEW2_BROWSING_DATA_KINDS_CACHE_STORAGE,
                    &ClearBrowsingDataCompletedHandler::create(Box::new(|_| { later(|a| a.say("Cleared cached files")); Ok(()) })),
                )
            })();
        }
    }
    fn update(&self) {
        if STORE {
            store::update(false, |words| { let w = words.to_owned(); later(move |a| a.say(&w)) });
            return;
        }
        self.say("Checking for updates…");
        std::thread::spawn(|| {
            let found = release::app(release::PLAYER).map(|a| update::find(a, true));
            later(move |a| match found {
                Some(Ok(Some(r))) if release::newer(&r.version, VERSION) => a.bar.run(&format!("offer({})", json!({"version": r.version, "beta": r.beta, "size": r.size}))),
                Some(Err(e)) => a.say(&e),
                _ => a.say("You have the newest version."),
            });
        });
    }
    fn install(&self) {
        if STORE { return; }
        std::thread::spawn(|| {
            let Some(own) = release::app(release::PLAYER) else { return };
            let done = update::find(own, true).and_then(|r| r.filter(|r| release::newer(&r.version, VERSION)).ok_or("You have the newest version.".to_owned())).and_then(|r| {
                update::download("Player", own, &r, |n| later(move |a| a.say(&format!("Downloading… {n}%")))).map(|f| (f, r.version))
            });
            later(move |a| match done {
                Ok((f, v)) if update::install(&f, own, &v) => { a.updating.set(true); window::close() }
                Ok(_) => a.say("Windows could not open the installer."),
                Err(e) => a.say(&e),
            });
        });
    }
    /// A pointer moved, so what it points at is lit instead.
    fn unlit(&self) { if self.lit.replace(false) { self.bar.run("byPointer()"); } }
    fn pad(&self, press: pad::Press, sony: bool) {
        use gilrs::Button::*;
        use pad::Press::*;
        if press != Gone { self.by_pad.set(Some(sony)); }
        let (panel, full) = { let s = self.s.borrow(); (s.busy(), s.video_full) };
        let typing = self.typing.open();
        let panel = panel || typing || self.nav.get();
        if press == Gone || !window::in_front() || panel {
            self.cursor.borrow_mut().input(&self.page,&self.bar,0,0,0,Some(false),true);
            if press == Gone || !window::in_front() { return; }
        }
        if typing {
            let k = match press {
                Arrow(k) => k.to_string(), Down(South) => "23".into(), Down(East) => "4".into(), Down(West) => "'back'".into(), Down(North) => "'space'".into(),
                Down(LeftTrigger) => "'left'".into(), Down(RightTrigger) => "'right'".into(), Down(Start) => "'done'".into(), Down(LeftThumb) => "'shift'".into(), _ => return,
            };
            self.bar.run(&format!("Keys.key({k})"));
            return;
        }
        if panel {
            let k = match press { Arrow(k) => k, Down(South) => 23, Down(East) | Down(Start) => 4, _ => return };
            self.lit.set(true);
            self.bar.run(&format!("key({k},{sony})"));
            return;
        }
        match press {
            Motion(x,y,w) => {
                self.unlit();
                self.cursor.borrow_mut().input(&self.page,&self.bar,x,y,w,None,false);
                let pos = self.cursor.borrow().position;
                if let Some((x,y)) = pos {
                    self.edge(x,y);
                    if (!window::is_full() || self.expanded.get()) && y < (BAR * window::scale(self.window)) as i32 {
                        self.nav.set(true);
                        pad::POINTER.store(false, Ordering::Relaxed);
                        self.cursor.borrow().hide();
                        self.bar.focus();
                        self.bar.run("navigateBar(true)");
                    }
                }
            }
            Down(South) if self.cursor.borrow().position.is_some_and(|(x,y)| self.strip.over_episode(x,y)) => self.edit_episode(true),
            Down(South) if self.cursor.borrow().position.is_some_and(|(x,y)| self.over_arrow(x,y)) => {
                self.nav.set(true);
                pad::POINTER.store(false, Ordering::Relaxed);
                self.cursor.borrow().hide();
                self.reveal();
                self.bar.focus();
                self.bar.run("navigateBar(true)");
            }
            Down(South) | Up(South) => {
                let held = self.cursor.borrow().on_bar();
                self.cursor.borrow_mut().input(&self.page,&self.bar,0,0,0,Some(press == Down(South)),false);
                let bar = if press == Up(South) { held } else { self.cursor.borrow().on_bar() };
                if press == Down(South) && !bar { self.before_press(); }
                if press == Up(South) {
                    if bar { self.bar.run(&format!("padField({sony})")) } else { self.look_for_field(sony) }
                }
            }
            Down(East) if full => self.page.run("document.exitFullscreen()"),
            Down(East) => unsafe { let _ = self.page.web.GoBack(); },
            Down(West) if full => { self.media("toggle", 0); }
            Down(West) => unsafe { let _ = self.page.web.Reload(); },
            Down(LeftTrigger) if full => { self.media("seek", -10); }
            Down(RightTrigger) if full => { self.media("seek", 10); }
            Down(LeftTrigger) => unsafe { let _ = self.page.web.GoBack(); },
            Down(RightTrigger) => unsafe { let _ = self.page.web.GoForward(); },
            Down(North) => {
                self.reveal();
                self.bar.focus();
                self.bar.run(&format!("address();typeIn(field,{sony})"));
            }
            Down(Start) => {
                self.reveal();
                self.bar.focus();
                self.bar.run("menu()");
            }
            _ => {}
        }
    }
}
/// Hands something to Cove, starting it when it is closed.
fn tell_cove(m: &Value) -> bool {
    link::show(link::HOME, m) || super::home::start(m)
}
/// Starts Cove Player with a message.
pub fn start(m: &Value) -> bool {
    super::launch(release::PLAYER, m)
}

struct Events;
impl window::Events for Events {
    fn resized(&self) {
        if let Some(a) = app() { a.layout(); }
    }
    fn moved(&self) { if let Some(a) = app() { a.night.update(true); } }
    fn active(&self, on: bool) {
        let Some(a) = app() else { return };
        a.watch_mouse(if on { 16 } else { 200 });
        a.night.update(true);
        if on {
            if a.s.borrow().busy() || a.typing.open() && !a.typing.in_page() { a.bar.focus() } else { a.page.focus() }
        } else {
            a.pad(pad::Press::Gone,false);
            a.strip.hide();
            // The pointer may be used here while another app is in front.
            a.rest.tick(true, &a.page, &a.bar);
            a.report(false);
        }
    }
    fn minimized(&self, on: bool) {
        if let Some(a) = app() { if on { a.report(false) } }
    }
    fn leaving(&self) {
        // Back to Cove if it is open, also from the taskbar. An update opens this app again instead.
        if app().is_some_and(|a| !a.updating.get()) { link::show(link::HOME, &json!({"op": "front"})); }
    }
    fn closing(&self) {
        let Some(a) = app() else { return };
        a.report(true);
        a.saved.flush();
        a.page.close();
        a.bar.close();
        APP.with(|x| x.borrow_mut().take());
    }
}

fn frame(f: &ICoreWebView2Frame, name: &str) {
    if let Some(a) = app() { a.rest.frame(f); }
    let ask: Rc<dyn Fn(&str, &str) -> String> = Rc::new(page_asks);
    let _ = View::share_frame(f, name, ask);
    let mut token = 0;
    unsafe {
        if let Ok(f2) = f.cast::<ICoreWebView2Frame2>() {
            let place = f.clone();
            let _ = f2.add_WebMessageReceived(&FrameWebMessageReceivedEventHandler::create(Box::new(move |_, args| {
                if let (Some(a), Some(args)) = (app(), args) {
                    a.heard(&taken(|t| args.TryGetWebMessageAsString(t)), Place::Frame(place.clone()));
                }
                Ok(())
            })), &mut token);
        }
        // Players often sit in a frame inside a frame.
        if let Ok(f7) = f.cast::<ICoreWebView2Frame7>() {
            let name = name.to_owned();
            let _ = f7.add_FrameCreated(&FrameChildFrameCreatedEventHandler::create(Box::new(move |_, args| {
                if let Some(f) = args.and_then(|a| a.Frame().ok()) { frame(&f, &name); }
                Ok(())
            })), &mut token);
        }
    }
}
/// What Cove's scripts in web pages may ask.
fn page_asks(name: &str, given: &str) -> String {
    let Some(a) = app() else { return String::new() };
    match name {
        "page" => {
            let top = a.s.borrow().top.clone();
            a.shield.page(given, if top.is_empty() { given } else { &top })
        }
        "named" => a.shield.named(given),
        _ => String::new(),
    }
}
fn scripts(host: &str, secret: &str) -> String {
    let mut all = text("page/start.js").replace("{host}", host).replace("{secret}", secret);
    for part in ["page/bridge.js", "page/shield.js", "page/session.js", "player/clues.js", "player/media.js"] {
        all += text(part);
        all.push('\n');
    }
    all + "if(window===top&&/^https?:/.test(location.protocol)){\n" + text("player/feed.js") + "\n" + text("player/player.js") + "\n}})();"
}
fn shortcut_keys(a: &Rc<Player>, key: u32, alt: bool) -> bool {
    // A question waits for its answer.
    if a.s.borrow().asking.open && ![0x7a, 0x1b].contains(&key) { return false; }
    use windows::Win32::UI::Input::KeyboardAndMouse::*;
    let ctrl = unsafe { GetKeyState(VK_CONTROL.0 as i32) } < 0;
    match VIRTUAL_KEY(key as u16) {
        VK_F11 if a.s.borrow().video_full => a.page.run("document.exitFullscreen()"),
        VK_F11 => a.full(!window::is_full()),
        VK_ESCAPE if window::is_full() && !a.s.borrow().video_full && !a.s.borrow().busy() => a.full(false),
        VK_L if ctrl => { a.reveal(); a.bar.focus(); a.bar.run("address()") }
        VK_D if alt => { a.reveal(); a.bar.focus(); a.bar.run("address()") }
        VK_F6 => { a.reveal(); a.bar.focus(); a.bar.run("menu()") }
        VK_HOME if alt => a.home(),
        VK_T | VK_N if ctrl => {}
        _ => return false,
    }
    true
}
fn keys(view: &View) -> Result<()> {
    let mut token = 0;
    unsafe {
        view.area.add_AcceleratorKeyPressed(&AcceleratorKeyPressedEventHandler::create(Box::new(|_, args| {
            let (Some(a), Some(args)) = (app(), args) else { return Ok(()) };
            let (mut kind, mut key) = (COREWEBVIEW2_KEY_EVENT_KIND::default(), 0);
            args.KeyEventKind(&mut kind)?;
            args.VirtualKey(&mut key)?;
            let alt = kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN;
            if (alt || kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN) && shortcut_keys(&a, key, alt) {
                args.SetHandled(true)?;
            }
            Ok(())
        })), &mut token)
    }
}
fn listen(page: &View, name: &str) -> Result<()> {
    let mut token = 0;
    let web = &page.web;
    unsafe {
        web.add_NavigationStarting(&NavigationStartingEventHandler::create(Box::new(|_, args| {
            let (Some(a), Some(args)) = (app(), args) else { return Ok(()) };
            let url = taken(|t| args.Uri(t));
            if url == GO {
                // Only the button on Cove's own warning can do this.
                args.SetCancel(true)?;
                let to = std::mem::take(&mut a.s.borrow_mut().warned);
                if !to.is_empty() {
                    a.shield.pass(&to);
                    later(move |a| a.page.go(&to));
                }
                return Ok(());
            }
            if let Some(q) = url.strip_prefix("https://cove.invalid/go?q=") {
                args.SetCancel(true)?;
                // Only Cove's start page can search this way.
                if a.s.borrow().url.starts_with(OWN) {
                    let words = url::form_urlencoded::parse(format!("q={q}").as_bytes()).next().map(|x| x.1.into_owned()).unwrap_or_default();
                    if let Some(to) = address::resolve(&words, a.saved.flag("search.lite", true)) { later(move |a| a.go(&to)); }
                }
                return Ok(());
            }
            if !["http:", "https:", "about:", "data:", "blob:"].iter().any(|s| url.starts_with(s)) {
                args.SetCancel(true)?;
                return Ok(());
            }
            a.s.borrow_mut().top = url;
            Ok(())
        })), &mut token)?;
        web.add_SourceChanged(&SourceChangedEventHandler::create(Box::new(|_, _| {
            let Some(a) = app() else { return Ok(()) };
            let url = a.page.at();
            {
                let mut s = a.s.borrow_mut();
                if url.starts_with("http") { s.top = url.clone(); }
                let other = s.url != url;
                s.note();
                s.viewing.located(&url);
                s.url = url;
                s.moved(other);
            }
            a.paint();
            Ok(())
        })), &mut token)?;
        web.add_HistoryChanged(&HistoryChangedEventHandler::create(Box::new(|_, _| { if let Some(a) = app() { a.paint() } Ok(()) })), &mut token)?;
        web.add_DocumentTitleChanged(&DocumentTitleChangedEventHandler::create(Box::new(|web, _| {
            let (Some(a), Some(web)) = (app(), web) else { return Ok(()) };
            let title = taken(|t| web.DocumentTitle(t));
            {
                let mut s = a.s.borrow_mut();
                let url = s.url.clone();
                // The warning page has this name and the address it stands in for.
                s.warned = if title == "Page blocked" && address::web(&url) { url } else { String::new() };
                s.viewing.titled(&title);
                s.title = title.clone();
                s.changed();
            }
            window::title(a.window, &if title.is_empty() { "Cove Player".into() } else { format!("{title} – Cove Player") });
            a.paint();
            Ok(())
        })), &mut token)?;
        web.add_ContainsFullScreenElementChanged(&ContainsFullScreenElementChangedEventHandler::create(Box::new(|web, _| {
            let (Some(a), Some(web)) = (app(), web) else { return Ok(()) };
            let mut on = BOOL(0);
            web.ContainsFullScreenElement(&mut on)?;
            thread_local! { static WAS: Cell<bool> = const { Cell::new(false) }; }
            // A window that already covered the screen stays that way after the video.
            if on.as_bool() { WAS.set(window::is_full()); }
            a.s.borrow_mut().video_full = on.as_bool();
            a.full(on.as_bool() || WAS.get());
            Ok(())
        })), &mut token)?;
        web.add_NewWindowRequested(&NewWindowRequestedEventHandler::create(Box::new(|_, args| {
            let (Some(a), Some(args)) = (app(), args) else { return Ok(()) };
            // New windows open in this page after a press, and never without one.
            args.SetHandled(true)?;
            let mut pressed = BOOL(0);
            args.IsUserInitiated(&mut pressed)?;
            let url = taken(|t| args.Uri(t));
            let from = a.s.borrow().url.clone();
            if pressed.as_bool() && address::web(&url) && !a.shield.popup(&url, &from) {
                later(move |a| a.page.go(&url));
            }
            Ok(())
        })), &mut token)?;
        web.add_ProcessFailed(&ProcessFailedEventHandler::create(Box::new(|_, args| {
            let mut kind = COREWEBVIEW2_PROCESS_FAILED_KIND::default();
            if let Some(args) = args { args.ProcessFailedKind(&mut kind)?; }
            if kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED {
                later(|a| { a.silent(); a.say("The page stopped. Reload to try again."); a.paint() });
            }
            Ok(())
        })), &mut token)?;
        web.add_WebMessageReceived(&WebMessageReceivedEventHandler::create(Box::new(|_, args| {
            if let (Some(a), Some(args)) = (app(), args) {
                a.heard(&taken(|t| args.TryGetWebMessageAsString(t)), Place::Page);
            }
            Ok(())
        })), &mut token)?;
        let name = name.to_owned();
        web.cast::<ICoreWebView2_4>()?.add_FrameCreated(&FrameCreatedEventHandler::create(Box::new(move |_, args| {
            if let Some(f) = args.and_then(|a| a.Frame().ok()) { frame(&f, &name); }
            Ok(())
        })), &mut token)?;
    }
    Ok(())
}
fn own_file(url: &str) -> Answer {
    let path = url.strip_prefix(OWN).unwrap_or("").split(['?', '#']).next().unwrap_or("");
    match super::asset(&format!("player/{path}")) {
        Some(d) => Answer::file(mime(path), d),
        None => Answer::none(),
    }
}

pub fn main() -> Result<()> {
    let first = link::argument();
    if link::show(link::PLAYER, &first.clone().unwrap_or_else(|| json!({"op": "show"}))) {
        return Ok(());
    }
    if !STORE { update::startup("Player"); }
    let hwnd = window::create(&window::Look { class: window::PLAYER_CLASS, title: "Cove Player", back: 0x450326 })?;
    window::maximize(hwnd);
    let folder = data("Player");
    let saved = Arc::new(Prefs::open(folder.join("settings.json")));
    let shield = Shield::new(saved.clone());
    let env = environment(&folder.join("Browser"), 9332)?;
    // Pages without a color of their own expect white, as in every browser.
    let host_window = || unsafe {
        use windows::Win32::UI::WindowsAndMessaging::*;
        CreateWindowExW(WINDOW_EX_STYLE(0), windows::core::w!("STATIC"), None,
            WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 1, 1,
            Some(hwnd), None, None, None)
    };
    let page = View::new(&env, hwnd, 0xffffff)?;
    let bar_host = host_window()?;
    let bar = View::new(&env, bar_host, 0x260345)?;
    bar.plain()?;
    let (host, secret) = (format!("c{}", token()), token());
    let a = Rc::new(Player { night: night::Night::new(hwnd, &saved.get("night")), bar_host, nav: Cell::new(false), expanded: Cell::new(false), rest: Default::default(), typing: Default::default(), strip: strip::Strip::new(hwnd)?, mouse_interval: Cell::new(0), last_mouse: Cell::new(None), by_pad: Cell::new(None), updating: Cell::new(false), lit: Cell::new(false), cursor: RefCell::new(super::cursor::Cursor::new(hwnd)?), window: hwnd, page, bar, shield, saved, secret: secret.clone(), s: RefCell::default(), ready: Cell::new(false), waiting: RefCell::new(first) });
    APP.with(|x| *x.borrow_mut() = Some(a.clone()));
    window::listen(Rc::new(Events));
    link::listen(link::PLAYER, |m| if let Some(a) = app() { a.asked(m) });

    a.page.share(&host, Rc::new(page_asks))?;
    a.page.script(&scripts(&host, &secret))?;
    listen(&a.page, &host)?;
    keys(&a.page)?;
    a.page.serve(|r| {
        let Some(a) = app() else { return Answer::Pass };
        if r.url.starts_with(OWN) { return own_file(&r.url); }
        if !r.url.starts_with("http") && !r.url.starts_with("ws") { return Answer::Pass; }
        let top = a.s.borrow().top.clone();
        let main = r.kind == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT && r.url.split('#').next() == top.split('#').next();
        a.shield.answer(&r.url, main, &top, r.header("Referer").as_deref(), r.header("Origin").as_deref(), Shield::kind(r.kind))
    })?;

    a.bar.share("cove", Rc::new(|name, given| {
        let Some(a) = app() else { return String::new() };
        a.control(name, &serde_json::from_str(given).unwrap_or(Value::Null)).to_string()
    }))?;
    keys(&a.bar)?;
    a.bar.serve(|r| if r.url.starts_with(OWN) { own_file(&r.url) } else { Answer::none() })?;
    a.bar.go("https://cove.invalid/bar.html");
    a.layout();
    a.watch_mouse(60);
    pad::POINTER.store(true, Ordering::Relaxed);
    pad::start("Player", |p, sony| later(move |a| a.pad(p, sony)));
    a.shield.prepare(|| later(|a| {
        a.ready.set(true);
        a.paint();
        match a.waiting.borrow_mut().take() {
            Some(m) => later(move |a| a.asked(m)),
            None => a.home(),
        }
        if !a.shield.state("")["asked"].as_bool().unwrap_or(true) { a.bar.run("askLists()") }
        let shield = a.shield.clone();
        std::thread::spawn(move || {
            std::thread::sleep(Duration::from_secs(20));
            shield.refresh();
        });
    }));

    drop(a);
    let _ = now();
    window::run();
    Ok(())
}
