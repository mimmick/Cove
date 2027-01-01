//! The built-in ad blocker: its lists, its settings, and the answer for each request. The same lists and rules as the Google Play version for TVs.
use super::view::Answer;
use super::{data, net, now, prefs, text, window};
use crate::address::host;
use base64::{engine::general_purpose::STANDARD, Engine};
use serde_json::{json, Value};
use std::collections::HashSet;
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex, RwLock};
use webview2_com::Microsoft::Web::WebView2::Win32::*;

struct Source {
    id: &'static str,
    name: &'static str,
    note: &'static str,
    url: &'static str,
    start: bool,
    trusted: bool,
}
const fn source(id: &'static str, name: &'static str, note: &'static str, url: &'static str, start: bool) -> Source {
    Source { id, name, note, url, start, trusted: !start }
}
// uBlock's own lists are GPL, so they do not ship with the app. The person turns them on, and they come from uBlock.
const SOURCES: [Source; 8] = [
    source("easylist", "EasyList", "Ads", "https://easylist.to/easylist/easylist.txt", true),
    source("easyprivacy", "EasyPrivacy", "Trackers", "https://easylist.to/easylist/easyprivacy.txt", true),
    source("urlhaus", "URLhaus", "Malicious domains", "https://malware-filter.gitlab.io/malware-filter/urlhaus-filter-domains-online.txt", true),
    source("ublock-filters", "uBlock filters", "Ads", "https://ublockorigin.github.io/uAssetsCDN/filters/filters.min.txt", false),
    source("ublock-privacy", "uBlock filters", "Privacy", "https://ublockorigin.github.io/uAssetsCDN/filters/privacy.min.txt", false),
    source("ublock-badware", "uBlock filters", "Badware", "https://ublockorigin.github.io/uAssetsCDN/filters/badware.min.txt", false),
    source("ublock-quick", "uBlock filters", "Quick fixes", "https://ublockorigin.github.io/uAssetsCDN/filters/quick-fixes.min.txt", false),
    source("ublock-unbreak", "uBlock filters", "Unbreak", "https://ublockorigin.github.io/uAssetsCDN/filters/unbreak.min.txt", false),
];
const FRESH: i64 = 4 * 24 * 60 * 60 * 1000;
const LARGEST: usize = 12 << 20;
/// The address of the button on Cove's own warning page.
pub const GO: &str = "https://cove.invalid/open-anyway";

pub struct Shield {
    saved: Arc<prefs::Prefs>,
    dir: PathBuf,
    rules: RwLock<Option<adblock::Engine>>,
    passed: Mutex<HashSet<String>>,
    busy: AtomicBool,
    one: Mutex<()>,
}
impl Shield {
    pub fn new(saved: Arc<prefs::Prefs>) -> Arc<Shield> {
        let dir = data("Player").join("lists");
        let _ = std::fs::create_dir_all(&dir);
        Arc::new(Shield { saved, dir, rules: RwLock::new(None), passed: Mutex::default(), busy: AtomicBool::new(false), one: Mutex::new(()) })
    }
    pub fn on(&self) -> bool {
        self.saved.flag("shield.on", true)
    }
    pub fn usable(&self) -> bool {
        self.rules.read().is_ok_and(|r| r.is_some())
    }
    fn uses(&self, s: &Source) -> bool {
        self.saved.flag(&format!("shield.list.{}", s.id), s.start)
    }
    /// Changes with the app, the chosen lists, their contents and the person's own filters.
    fn stamp(&self) -> String {
        use sha2::{Digest, Sha256};
        let mut s = format!("{}|{}", crate::VERSION, self.saved.text("shield.own", ""));
        for l in SOURCES.iter().filter(|l| self.uses(l)) {
            let changed = std::fs::metadata(self.dir.join(format!("{}.txt", l.id))).and_then(|m| m.modified()).ok();
            s += &format!("|{}{:?}", l.id, changed);
        }
        Sha256::digest(s).iter().map(|b| format!("{b:02x}")).collect()
    }
    /// Gets the rules ready, then calls back on the window's thread.
    pub fn prepare(self: &Arc<Self>, done: impl FnOnce() + Send + 'static) {
        let me = self.clone();
        std::thread::spawn(move || {
            let kept = (me.saved.text("shield.built", "") == me.stamp()).then(|| std::fs::read(me.dir.join("rules.dat")).ok()).flatten().and_then(|d| coveblock::load(&d));
            match kept {
                Some(e) => if let Ok(mut r) = me.rules.write() { *r = Some(e) },
                None => me.build(),
            }
            window::post(done);
        });
    }
    fn build(&self) {
        let _one = self.one.lock();
        let stamp = self.stamp();
        let mut lists = Vec::new();
        for l in SOURCES.iter().filter(|l| self.uses(l)) {
            let own = std::fs::read(self.dir.join(format!("{}.txt", l.id))).ok().map(|b| String::from_utf8_lossy(&b).into_owned());
            let shipped = || super::asset(&format!("lists/{}.txt", l.id)).map(|b| String::from_utf8_lossy(b).into_owned());
            lists.extend(own.or_else(shipped).map(|t| (t, l.trusted)));
        }
        lists.push((self.saved.text("shield.own", ""), true));
        let engine = coveblock::build(lists);
        let bytes = engine.serialize();
        if let Ok(mut r) = self.rules.write() {
            *r = Some(engine);
        }
        if prefs::write(&self.dir.join("rules.dat"), &bytes).is_ok() {
            self.saved.set("shield.built", stamp);
        }
    }
    /// True when the list changed.
    fn download(&self, l: &Source) -> Result<bool, String> {
        let file = self.dir.join(format!("{}.txt", l.id));
        let key = format!("shield.tag.{}", if l.id=="urlhaus" {"urlhaus-domains"} else {l.id});
        let tag = self.saved.text(&key, "");
        let headers: &[(&str, &str)] = if !tag.is_empty() && file.is_file() { &[("If-None-Match", &tag)] } else { &[] };
        let mut r = net::request(l.url, headers, LARGEST)?;
        if r.status == 304 {
            return Ok(false);
        }
        if l.id == "urlhaus" && r.status == 200 {
            let input = std::str::from_utf8(&r.body).map_err(|_| "Invalid domain list".to_owned())?;
            if !input.starts_with("# Title: Online Malicious Domains") { return Err("Wrong domain list".into()); }
            let mut rules = String::from("! URLhaus domains\n");
            let mut count = 0;
            for domain in input.lines().map(str::trim) {
                if domain.is_empty() || domain.starts_with('#') { continue; }
                if domain.len() > 253 || !domain.contains('.') || !domain.split('.').all(|s| !s.is_empty() && s.len() <= 63 && s.bytes().all(|b| b.is_ascii_alphanumeric() || b==b'-')) { continue; }
                rules.push_str(&format!("||{domain}^\n"));
                count += 1;
            }
            if count < 10 { return Err("Incomplete domain list".into()); }
            r.body = rules.into_bytes();
        }
        // A sign-in page of a hotel or an error page is not a list.
        let head = String::from_utf8_lossy(&r.body[..r.body.len().min(400)]).trim().to_owned();
        if r.status != 200 || r.body.len() < 200 || !(head.starts_with('!') || head.starts_with("[Adblock")) || head.contains("<html") {
            return Err("Not a filter list".into());
        }
        prefs::write(&file, &r.body).map_err(|e| e.to_string())?;
        self.saved.set(&key, r.header("etag").unwrap_or(""));
        Ok(true)
    }
    /// Says how many lists changed and how many failed. `rebuild` applies the lists even when none changed.
    pub fn update(self: &Arc<Self>, rebuild: bool, done: impl FnOnce(usize, Vec<String>) + Send + 'static) {
        if self.busy.swap(true, Ordering::SeqCst) {
            return;
        }
        let me = self.clone();
        std::thread::spawn(move || {
            let (mut changed, mut failed) = (0, Vec::new());
            for l in SOURCES.iter().filter(|l| me.uses(l)) {
                match me.download(l) {
                    Ok(c) => changed += usize::from(c),
                    Err(_) => failed.push(format!("{} ({})", l.name, l.note)),
                }
            }
            if changed > 0 || rebuild {
                me.build();
            }
            if failed.is_empty() {
                me.saved.set("shield.checked", now());
            }
            me.busy.store(false, Ordering::SeqCst);
            window::post(move || done(changed, failed));
        });
    }
    /// A quiet check, at most once every four days.
    pub fn refresh(self: &Arc<Self>) {
        if self.on() && now() - self.saved.number("shield.checked") > FRESH {
            self.update(false, |_, _| ());
        }
    }
    fn sites(&self) -> Vec<String> {
        self.saved.get("shield.open").as_array().into_iter().flatten().filter_map(|v| v.as_str().map(str::to_owned)).collect()
    }
    /// The person turned blocking off for this site.
    pub fn open(&self, url: &str) -> bool {
        self.saved.with_array("shield.open", |sites| {
            if sites.is_empty() { return false; }
            let h = host(url);
            sites.iter().filter_map(Value::as_str).any(|site| h == site ||
                h.strip_suffix(site).is_some_and(|prefix| prefix.ends_with('.')))
        })
    }
    fn works(&self, top: &str) -> bool {
        self.on() && !self.open(top)
    }
    fn ask<T>(&self, f: impl FnOnce(&adblock::Engine) -> T) -> Option<T> {
        self.rules.read().ok()?.as_ref().map(f)
    }
    pub fn page(&self, url: &str, top: &str) -> String {
        if !self.works(top) { return "null".into(); }
        self.ask(|e| coveblock::page(e, url)).unwrap_or_else(|| "null".into())
    }
    pub fn named(&self, query: &str) -> String {
        self.ask(|e| coveblock::named(e, query)).unwrap_or_default()
    }
    pub fn popup(&self, url: &str, top: &str) -> bool {
        self.works(top) && self.ask(|e| coveblock::check(e, url, top, "popup")).flatten().is_some()
    }
    pub fn pass(&self, url: &str) {
        if let Ok(mut p) = self.passed.lock() { p.insert(host(url)); }
    }
    pub fn kind(context: COREWEBVIEW2_WEB_RESOURCE_CONTEXT) -> &'static str {
        match context {
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT => "subdocument",
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_STYLESHEET => "stylesheet",
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_IMAGE => "image",
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_MEDIA => "media",
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FONT => "font",
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_SCRIPT => "script",
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_XML_HTTP_REQUEST | COREWEBVIEW2_WEB_RESOURCE_CONTEXT_FETCH | COREWEBVIEW2_WEB_RESOURCE_CONTEXT_EVENT_SOURCE => "xmlhttprequest",
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_WEBSOCKET => "websocket",
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT_PING => "ping",
            _ => "other",
        }
    }
    /// `main` is for the page itself, which gets a warning instead of nothing.
    pub fn answer(&self, url: &str, main: bool, top: &str, from: Option<&str>, origin: Option<&str>, kind: &str) -> Answer {
        if main {
            let known = self.passed.lock().is_ok_and(|p| p.contains(&host(url)));
            if known || !self.works(url) || self.ask(|e| coveblock::check(e, url, url, "document")).flatten().is_none() {
                return Answer::Pass;
            }
            return Answer::file("text/html; charset=utf-8", text("player/warning.html").replace("{site}", &host(url)));
        }
        if !self.works(top) {
            return Answer::Pass;
        }
        let from = from.filter(|f| f.starts_with("http")).unwrap_or(top);
        let Some(hit) = self.ask(|e| coveblock::check(e, url, from, kind)).flatten() else { return Answer::Pass };
        let mut headers = format!("Cache-Control: no-store\r\nAccess-Control-Allow-Origin: {}", origin.unwrap_or("*"));
        if origin.is_some() {
            headers += "\r\nAccess-Control-Allow-Credentials: true";
        }
        // A stand-in is a data address: data:TYPE;base64,DATA
        let stand = hit.strip_prefix("data:").and_then(|h| h.split_once(";base64,")).and_then(|(t, d)| Some((t, STANDARD.decode(d).ok()?)));
        match stand {
            Some((t, body)) => Answer::Reply { status: 200, headers: format!("{headers}\r\nContent-Type: {t}"), body },
            None => Answer::Reply { status: 403, headers: format!("{headers}\r\nContent-Type: text/plain"), body: Vec::new() },
        }
    }
    /// For the settings screen.
    pub fn state(&self, url: &str) -> Value {
        let lists: Vec<Value> = SOURCES.iter().map(|s| json!({"id": s.id, "name": format!("{}  ·  {}", s.name, s.note), "on": self.uses(s)})).collect();
        json!({"on": self.on(), "usable": self.usable(), "open": self.open(url), "lists": lists, "own": self.saved.text("shield.own", ""), "asked": self.saved.flag("shield.asked", false)})
    }
    pub fn allow(&self, url: &str, on: bool) {
        let site = host(url).trim_start_matches("www.").to_owned();
        let mut all = self.sites();
        all.retain(|s| *s != site && !(site.ends_with(&format!(".{s}"))));
        if on && !site.is_empty() {
            all.push(site);
        }
        self.saved.set("shield.open", all);
    }
    /// Saves the choice of lists. "ublock" stands for all of uBlock's.
    pub fn choose(&self, on: &[String]) {
        for s in &SOURCES {
            self.saved.set(&format!("shield.list.{}", s.id), on.iter().any(|o| o == s.id || o == "ublock" && s.trusted) || on.iter().any(|o| o == "ublock") && self.uses(s));
        }
    }
}
