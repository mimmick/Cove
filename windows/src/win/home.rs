//! Cove itself: the home screen, made of the pages that the TV version uses.
use super::apps::{self, Target};
use super::view::{environment, finish, Answer, View};
use super::{data, js, link, mime, net, now, open, pad, prefs::{self, Prefs}, release_notes, startup, store, token, update, window};
use crate::{address, catalog, release, STORE, VERSION};
use base64::{engine::general_purpose::STANDARD, Engine};
use serde_json::{json, Value};
use std::cell::{Cell, RefCell};
use std::collections::HashMap;
use std::io::Read;
use std::path::{Path, PathBuf};
use std::rc::Rc;
use std::sync::atomic::{AtomicBool, AtomicI64, AtomicU32, AtomicU64, Ordering};
use std::sync::mpsc::{channel, Sender};
use std::sync::Arc;
use webview2_com::Microsoft::Web::WebView2::Win32::*;
use webview2_com::*;
use windows::core::Result;
use windows::Win32::Foundation::{HWND, RECT};
use windows::Win32::System::Power::{SetThreadExecutionState, ES_CONTINUOUS, ES_DISPLAY_REQUIRED};
use windows::Win32::UI::Shell::{FOLDERID_Music, FOLDERID_Pictures, FOLDERID_Videos};

const OWN: &str = "https://cove.invalid/";
/// One more than the last tile design there is.
const DESIGNS: i64 = 316_466_533_417_008;
const VIDEO: &[&str] = &["mp4", "mkv", "avi", "mov", "wmv", "webm", "m4v", "ts"];
const MUSIC: &[&str] = &["mp3", "flac", "m4a", "wav", "ogg", "opus", "aac", "wma"];

/// Goes up when the window is hidden, so late answers for it are dropped.
static EPOCH: AtomicU32 = AtomicU32::new(0);
static ROUND: AtomicU32 = AtomicU32::new(0);
static SHOWN: AtomicBool = AtomicBool::new(true);
static TOUCHED: AtomicI64 = AtomicI64::new(0);
static NEXT: AtomicU64 = AtomicU64::new(1);

type Job = Box<dyn FnOnce() + Send>;
/// One thread that does its jobs in order.
struct Lane(Sender<Job>);
impl Lane {
    fn new() -> Lane {
        let (send, get) = channel::<Job>();
        std::thread::spawn(move || while let Ok(job) = get.recv() { job() });
        Lane(send)
    }
    /// Does the work, then gives the result to the page unless the window was hidden meanwhile.
    fn page(&self, work: impl FnOnce() -> String + Send + 'static, code: impl FnOnce(&str) -> String + Send + 'static) {
        let epoch = EPOCH.load(Ordering::Relaxed);
        let _ = self.0.send(Box::new(move || {
            if epoch != EPOCH.load(Ordering::Relaxed) { return; }
            let answer = work();
            let code = code(&answer);
            later(move |a| if epoch == EPOCH.load(Ordering::Relaxed) { a.run(&code) });
        }));
    }
}
#[derive(Default)]
struct State {
    targets: HashMap<String, Target>,
    tiles: Arc<Vec<Value>>,
    tiles_dirty: bool,
    previews: Option<(String,i64,Vec<Value>)>,
    revision: u64,
    scanning: bool,
    installing: bool,
    rescan: bool,
    scanned: i64,
    files: Vec<Value>,
    looking: bool,
    looked: i64,
    /// Photos the screensaver may show: the album, and whether to show names.
    album: Option<(String, bool)>,
    photos: Vec<PathBuf>,
    saver: bool,
    profile_busy: bool,
}
struct Home {
    window: HWND,
    view: View,
    saved: Arc<Prefs>,
    s: RefCell<State>,
    ready: Cell<bool>,
    waiting: RefCell<Vec<Value>>,
    scores: Lane,
    posters: Lane,
    titles: Lane,
    art: Lane,
}
thread_local! { static APP: RefCell<Option<Rc<Home>>> = const { RefCell::new(None) }; }
fn app() -> Option<Rc<Home>> {
    APP.with(|a| a.borrow().clone())
}
fn later(job: impl FnOnce(&Rc<Home>) + Send + 'static) {
    window::post(move || if let Some(a) = app() { job(&a) });
}
/// Starts Cove with a message.
pub fn start(m: &Value) -> bool {
    super::launch(release::HOME, m)
}
fn to_player(m: &Value) -> bool {
    link::show(link::PLAYER, m) || super::player::start(m)
}
pub(super) fn cache() -> PathBuf {
    let dir = data("Home").join("cache");
    let _ = std::fs::create_dir_all(&dir);
    dir
}
/// A name for a cached address.
pub(super) fn named(url: &str) -> String {
    use sha2::{Digest, Sha256};
    Sha256::digest(url).iter().take(16).map(|b| format!("{b:02x}")).collect()
}
/// Removes what was used longest ago until the folder is small enough.
pub(super) fn trim(dir: &Path, bytes: u64) {
    let mut all: Vec<_> = std::fs::read_dir(dir).into_iter().flatten().flatten().filter_map(|f| f.metadata().ok().map(|m| (m.modified().ok(), m.len(), f.path()))).collect();
    if all.iter().map(|entry| entry.1).sum::<u64>() <= bytes { return; }
    all.sort_by(|a, b| b.0.cmp(&a.0));
    let mut size = 0;
    for (_, len, path) in all {
        size += len;
        if size > bytes { let _ = std::fs::remove_file(path); }
    }
}
pub(super) fn young(path: &Path, days: u64) -> Option<Vec<u8>> {
    let age = std::fs::metadata(path).ok()?.modified().ok()?.elapsed().unwrap_or_default();
    (age.as_secs() < days * 86_400).then(|| std::fs::read(path).ok()).flatten().filter(|d| !d.is_empty())
}
pub(super) fn fetch(url: &str, limit: usize, allowed: impl Fn(&str) -> bool) -> std::result::Result<Vec<u8>, String> {
    let mut out = Vec::new();
    net::stream(url, allowed)?.take(limit as u64 + 1).read_to_end(&mut out).map_err(|e| e.to_string())?;
    if out.len() > limit { Err("Too large".into()) } else { Ok(out) }
}
fn cover(id: &str, wide: bool) -> PathBuf {
    let dir = cache().join("my-list");
    let _ = std::fs::create_dir_all(&dir);
    dir.join(format!("{id}{}.jpg", if wide { "-wide" } else { "" }))
}
/// A poster or background for a title, made small once and kept.
fn list_art(id: &str, wide: bool) -> Option<Vec<u8>> {
    let file = cover(id, wide);
    if let Some(d) = young(&file, 180) { return Some(d); }
    let url = format!("https://images.metahub.space/{}{id}/img", if wide { "background/medium/" } else { "poster/small/" });
    let data = fetch(&url, 2_500_000, |h| !h.is_empty()).ok()?;
    let image = image::load_from_memory(&data).ok()?;
    let edge = if wide { 1280 } else { 480 };
    let image = if image.width().max(image.height()) > edge { image.resize(edge, edge, image::imageops::FilterType::Triangle) } else { image };
    let mut out = Vec::new();
    image::codecs::jpeg::JpegEncoder::new_with_quality(&mut out, 84).encode_image(&image.to_rgb8()).ok()?;
    if prefs::write(&file, &out).is_ok() {
        if let Some(d) = file.parent() { trim(d, 40 << 20); }
    }
    Some(out)
}
fn banner_art(url: &str) -> Option<Vec<u8>> {
    let dir = cache().join("posters");
    let _ = std::fs::create_dir_all(&dir);
    let file = dir.join(named(url));
    if let Some(d) = young(&file, 14) { return Some(d); }
    let data = net::get(url, 340_000).ok()?;
    let (w, h) = image::ImageReader::new(std::io::Cursor::new(&data)).with_guessed_format().ok()?.into_dimensions().ok()?;
    if w > 1200 || h > 1400 { return None; }
    if prefs::write(&file, &data).is_ok() { trim(&dir, 20 << 20); }
    Some(data)
}
/// Photos of the online gallery, from the one host that has them.
fn online_photo(url: &str) -> Option<Vec<u8>> {
    let dir = cache().join("gallery");
    let _ = std::fs::create_dir_all(&dir);
    let file = dir.join(named(url));
    if let Some(d) = young(&file, 30) { return Some(d); }
    let data = fetch(url, 5 << 20, |h| h.ends_with(".googleusercontent.com")).ok()?;
    image::guess_format(&data).ok()?;
    if prefs::write(&file, &data).is_ok() { trim(&dir, 80 << 20); }
    Some(data)
}
/// Landscape photos in Pictures, and the names of its folders.
fn pictures(album: &str) -> Vec<PathBuf> {
    apps::files(&FOLDERID_Pictures, &["jpg", "jpeg", "png", "webp"], 2000).into_iter()
        .filter(|p| album.is_empty() || folder(p) == album)
        .filter(|p| image::image_dimensions(p).is_ok_and(|(w, h)| w > h))
        .collect()
}
fn folder(p: &Path) -> String {
    p.parent().and_then(|d| d.file_name()).map(|n| n.to_string_lossy().into_owned()).unwrap_or_default()
}
fn answer(id: u64, a: impl FnOnce() -> Answer + Send + 'static) -> Answer {
    std::thread::spawn(move || {
        let a = a();
        window::post(move || finish(id, a));
    });
    Answer::Later(id)
}
fn serve(url: &str) -> Answer {
    let Some(a) = app() else { return Answer::none() };
    if let Some(path) = url.strip_prefix(OWN) {
        let path = path.split(['?', '#']).next().unwrap_or("");
        let id = NEXT.fetch_add(1, Ordering::Relaxed);
        if path == "photos" {
            let Some((album, names)) = a.s.borrow().album.clone() else { return Answer::file("application/json", "[]") };
            return answer(id, move || {
                let all = pictures(&album);
                let list: Vec<Value> = all.iter().enumerate().map(|(i, p)| json!({"url": format!("/photo/{i}"), "author": if names { p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default() } else { String::new() }})).collect();
                later(move |a| a.s.borrow_mut().photos = all);
                Answer::file("application/json", Value::from(list).to_string())
            });
        }
        if let Some(p) = path.strip_prefix("photo/").and_then(|n| n.parse::<usize>().ok()) {
            let Some(p) = a.s.borrow().photos.get(p).cloned() else { return Answer::none() };
            return answer(id, move || std::fs::read(&p).map_or_else(|_| Answer::none(), |d| Answer::file(mime(&p.to_string_lossy()), d)));
        }
        return match super::asset(&format!("home/{path}")) {
            Some(d) => Answer::file(mime(path), d),
            None => Answer::none(),
        };
    }
    let u = match url::Url::parse(url) { Ok(u) if u.scheme() == "https" => u, _ => return if url.starts_with("data:") || url.starts_with("blob:") { Answer::Pass } else { Answer::none() } };
    match u.host_str().unwrap_or("") {
        "api.open-meteo.com" if u.path() == "/v1/forecast" => Answer::Pass,
        "geocoding-api.open-meteo.com" if u.path() == "/v1/search" => Answer::Pass,
        "lh3.googleusercontent.com" | "lh4.googleusercontent.com" | "lh5.googleusercontent.com" | "lh6.googleusercontent.com" => {
            let url = url.to_owned();
            answer(NEXT.fetch_add(1, Ordering::Relaxed), move || online_photo(&url).map_or_else(Answer::none, |d| Answer::file("image/jpeg", d)))
        }
        _ => Answer::none(),
    }
}

impl Home {
    fn run(&self, code: &str) {
        if self.ready.get() { self.view.run(code); }
    }
    fn toast(&self, words: &str) {
        self.run(&format!("toast({})", js(words)));
    }
    /// The pages are drawn for a 16:9 screen, so other shapes get plain edges.
    fn layout(&self) {
        let r = window::size(self.window);
        let (w, h) = (r.right.min(r.bottom * 16 / 9), r.bottom.min(r.right * 9 / 16));
        // A sliver of an edge looks like a mistake.
        let (w, h) = (if r.right - w < 6 { r.right } else { w }, if r.bottom - h < 6 { r.bottom } else { h });
        let (x, y) = ((r.right - w) / 2, (r.bottom - h) / 2);
        self.view.place(RECT { left: x, top: y, right: x + w, bottom: y + h });
    }
    fn list(&self, key: &str) -> Vec<Value> {
        serde_json::from_str(&self.saved.text(key, "[]")).unwrap_or_default()
    }
    fn scan(&self, force: bool) {
        {
            let mut s = self.s.borrow_mut();
            if s.scanning { s.rescan |= force; return; }
            if !force && now() - s.scanned < 60_000 { return; }
            s.scanning = true;
        }
        // Snapshot by reference. Index and compare large embedded images off the UI thread.
        let (previous, dirty) = {
            let s = self.s.borrow();
            (Arc::clone(&s.tiles), s.tiles_dirty)
        };
        std::thread::spawn(move || {
            let known = previous.iter().filter_map(|t| Some((t["id"].as_str()?, t))).collect::<HashMap<_, _>>();
            let mut found = apps::scan(&known);
            for tile in &mut found.tiles { super::art::cached(tile); }
            let different = *previous != found.tiles;
            let saved = if dirty || different {
                // Move the array through the cache envelope without cloning its images.
                let mut cache = json!({"version": VERSION});
                cache["tiles"] = Value::Array(std::mem::take(&mut found.tiles));
                let ok = serde_json::to_vec(&cache).is_ok_and(|bytes|
                    prefs::write(&data("Home").join("tiles.json"), &bytes).is_ok());
                if let Value::Array(tiles) = cache["tiles"].take() { found.tiles = tiles; }
                ok
            } else { true };
            let snapshot = Arc::downgrade(&previous);
            drop(previous);
            later(move |a| {
                let changed = {
                    let mut s = a.s.borrow_mut();
                    s.scanning = false;
                    s.scanned = now();
                    s.targets = found.targets;
                    let changed = if Arc::as_ptr(&s.tiles) == snapshot.as_ptr() { different } else { *s.tiles != found.tiles };
                    s.tiles_dirty = !saved;
                    if changed {
                        s.tiles = Arc::new(found.tiles);
                        s.revision += 1;
                    }
                    changed
                };
                if changed { a.run("refresh()"); }
                if a.s.borrow().rescan { a.s.borrow_mut().rescan = false; a.scan(true); return; }
                let ids = a.s.borrow().tiles.iter().filter(|t| t["wide"] != true)
                    .filter_map(|t| t["id"].as_str()?.strip_prefix("steam:")?.parse().ok()).collect();
                let games=a.s.borrow().tiles.iter().filter(|t|super::art::needs_grid(t))
                    .filter_map(|t|Some((t["id"].as_str()?.to_owned(),t["name"].as_str()?.to_owned()))).collect();
                let display=|id:String,art:Value| later(move |a| {
                    let mut state = a.s.borrow_mut();
                    if let Some(t) = Arc::make_mut(&mut state.tiles).iter_mut().find(|t| t["id"] == id && t["wide"] != true) {
                        super::art::apply(t,art);
                        state.tiles_dirty = true;
                        state.revision += 1;
                        drop(state);
                        a.run("refresh()");
                    }
                });
                super::art::background(ids,a.saved.clone(),display);
                super::art::fill(games,a.saved.clone(),display);
            });
        });
    }
    /// Shows the tiles from last time right away. They can be opened once the first look at the Start menu is done.
    fn restore(&self) {
        let Some(mut old) = std::fs::read(data("Home").join("tiles.json")).ok().and_then(|d| serde_json::from_slice::<Value>(&d).ok()) else { return };
        if old["version"] != VERSION { return; }
        let mut s = self.s.borrow_mut();
        let Value::Array(tiles) = old["tiles"].take() else { return };
        s.tiles = Arc::new(tiles);
        s.revision += 1;
    }
    fn media(&self, force: bool) {
        {
            let mut s = self.s.borrow_mut();
            if s.looking || !force && s.looked > 0 && now() - s.looked < 60_000 { return; }
            s.looking = true;
        }
        std::thread::spawn(|| {
            let mut files = Vec::new();
            for (place, kinds, name) in [(&FOLDERID_Videos, VIDEO, "Video"), (&FOLDERID_Music, MUSIC, "Music")] {
                for p in apps::files(place, kinds, 2000) {
                    files.push(json!({"id": format!("file:{}", p.display()), "name": p.file_stem().map(|n| n.to_string_lossy().into_owned()), "type": name}));
                }
            }
            later(move |a| {
                let changed = {
                    let mut s = a.s.borrow_mut();
                    s.looking = false;
                    s.looked = now();
                    let changed = s.files != files;
                    s.files = files;
                    changed
                };
                if changed { a.run("filesChanged()"); }
            });
        });
    }
    /// Opens a website in Cove Player. With a snapshot, the player says how long it was watched.
    fn browse(&self, url: &str, label: &str, season: i64, episode: i64, counts: Value, snapshot: Option<Value>, clues: Value) {
        for k in ["visit", "manualS", "manualE", "snapshot", "elapsed", "returned", "timedPlayback", "answer", "steps", "declined"] {
            self.saved.set(&format!("watch.{k}"), Value::Null);
        }
        let mut m = json!({"op": "open", "url": url, "label": label, "season": season, "episode": episode, "counts": counts, "clues": clues});
        if let Some(s) = snapshot {
            let id = token();
            self.saved.set("watch.visit", id.as_str());
            self.saved.set("watch.snapshot", s);
            m["visit"] = id.into();
        }
        if !to_player(&m) { self.run("Win.getPlayer()"); }
    }
    fn returned(&self, live_only: bool) -> String {
        if live_only && !self.saved.flag("watch.going", false) { return String::new(); }
        let elapsed = self.saved.number("watch.elapsed");
        if elapsed == 0 { return String::new(); }
        let mut v = self.saved.get("watch.snapshot");
        let age = now() - self.saved.number("watch.returned");
        let (s, e) = (self.saved.number("watch.manualS"), self.saved.number("watch.manualE"));
        let timed = self.saved.flag("watch.timedPlayback", false);
        let (steps, declined, answer) = (self.saved.number("watch.steps"), self.saved.flag("watch.declined", false), self.saved.get("watch.answer"));
        // The player is still open, so more can follow from the new place.
        let going = self.saved.flag("watch.going", false) && s > 0 && v.is_object();
        if going {
            let mut next = v.clone();
            next["season"] = s.into();
            next["episode"] = e.into();
            self.saved.set("watch.snapshot", next);
        }
        for k in ["visit", "snapshot", "elapsed", "returned", "answer"] {
            if going && matches!(k, "visit" | "snapshot") { continue; }
            self.saved.set(&format!("watch.{k}"), Value::Null);
        }
        if !(0..3_600_000).contains(&age) || elapsed < 60_000 && s == 0 && steps == 0 && !answer.is_object() || !v.is_object() { return String::new(); }
        for (k, x) in [("going", going.into()), ("manualS", s.into()), ("manualE", e.into()), ("steps", steps.into()), ("declined", declined.into()), ("answer", answer), ("timedPlayback", timed.into()), ("elapsed", elapsed.into())] {
            v[k] = x;
        }
        v.to_string()
    }
    /// A message from Cove Player, or from starting Cove again.
    fn heard(&self, m: Value) {
        if !self.ready.get() {
            self.waiting.borrow_mut().push(m);
            return;
        }
        match m["op"].as_str() {
            Some("playback") => {
                if !self.saved.flag("watch.webDetect", true) { return; }
                let stamp = now().max(self.saved.number("watch.webStamp") + 1);
                let mut e = json!({"time": stamp, "browser": true, "complete": m["finished"] == true});
                for k in ["media", "album", "page", "file"] {
                    if let Some(s) = m[k].as_str().filter(|s| s.len() <= 250 && !s.contains("://")) { e[k] = s.into(); }
                }
                self.saved.set("watch.webEvent", e);
                self.saved.set("watch.webStamp", stamp);
                self.run("myList.homeState()");
            }
            Some("visit") => {
                let id = self.saved.text("watch.visit", "");
                if id.is_empty() || m["visit"] != id.as_str() { return; }
                let (s, e) = (m["manualS"].as_i64().unwrap_or(0), m["manualE"].as_i64().unwrap_or(0));
                let manual = (1..=999).contains(&s) && (1..=9999).contains(&e);
                let answer = Some(&m["answer"]).filter(|a| a.is_object() && a.to_string().len() <= 1000).cloned().unwrap_or(Value::Null);
                let told = manual || answer.is_object();
                let elapsed = m["elapsed"].as_i64().unwrap_or(0).max(i64::from(told));
                if !(1..=86_400_000).contains(&elapsed) || !told && elapsed <= self.saved.number("watch.elapsed") { return; }
                self.saved.set("watch.manualS", if manual { s } else { 0 });
                self.saved.set("watch.manualE", if manual { e } else { 0 });
                self.saved.set("watch.going", m["going"] == true);
                self.saved.set("watch.answer", answer);
                self.saved.set("watch.steps", m["steps"].as_i64().unwrap_or(0).clamp(0, 100));
                self.saved.set("watch.declined", m["declined"] == true);
                self.saved.set("watch.timedPlayback", m["timedPlayback"] == true);
                self.saved.set("watch.elapsed", elapsed);
                self.saved.set("watch.returned", now());
                self.run(if m["going"] == true { "myList.liveVisit()" } else { "myList.checkVisit()" });
            }
            Some("pin") => {
                let (url, label) = (m["url"].as_str().unwrap_or(""), m["label"].as_str().unwrap_or("").trim().to_owned());
                if !address::web(url) || label.is_empty() { return; }
                let old = self.list("sites").iter().find(|t| t["url"] == url).and_then(|t| t["design"].as_i64()).unwrap_or(1_863_728);
                window::show(self.window);
                self.run(&format!("Win.pin({},{},{old})", js(url), js(&label)));
            }
            Some("source") => {
                let url = m["url"].as_str().unwrap_or("");
                if !address::web(url) { return; }
                window::show(self.window);
                self.run(&format!("Win.source({},{})", js(url), m["id"].as_str().filter(|i| catalog::valid(i)).map_or("null".into(), js)));
            }
            _ => window::show(self.window),
        }
    }
    fn full(&self, on: bool) {
        window::full(self.window, on);
        self.saved.set("full", on);
        self.layout();
    }
    fn get(&self, id: &str) {
        self.run(&format!("Win.get({})", js(id)));
    }
    fn launch(&self, id: &str, season: i64, episode: i64) {
        if id == "@settings" {
            open("ms-settings:");
            return;
        }
        if id.starts_with("site:") {
            if let Some(t) = self.list("sites").iter().find(|t| t["id"] == id) {
                let url = t["url"].as_str().unwrap_or("");
                if address::web(url) {
                    let estimate = serde_json::from_str::<Value>(&self.saved.text("prefs", "{}")).ok().and_then(|p| p["watch"]["estimate"].as_bool()).unwrap_or(true);
                    let snapshot = estimate.then(|| json!({"site": id, "started": now()}));
                    self.browse(url, t["name"].as_str().unwrap_or(""), season, episode, Value::Null, snapshot, Value::Null);
                }
            }
            return;
        }
        if id.starts_with("file:") {
            let known = self.s.borrow().files.iter().any(|f| f["id"] == id);
            if !known || !open(&id[5..]) { self.toast("Unable to open. Check for a compatible app."); }
            return;
        }
        let target = self.s.borrow().targets.get(id).cloned();
        let done = match target {
            Some(Target::App(app)) => open(&format!("shell:AppsFolder\\{app}")),
            Some(Target::Epic(game)) => open(&format!("com.epicgames.launcher://apps/{game}?action=launch&silent=true")),
            Some(Target::Steam(game)) => open(&format!("steam://rungameid/{game}")),
            Some(Target::Get) => {
                self.get(id);
                true
            }
            None if self.s.borrow().scanning => {
                self.toast("Still reading your apps. Try again in a moment.");
                true
            }
            None => false,
        };
        if !done { self.toast("Unable to open. The app may have been removed."); }
    }
    fn download(&self, key: String, ticket: i64, home: bool, chosen: bool) {
        if key.len() >= 100 { return; }
        let (epoch, round) = (EPOCH.load(Ordering::Relaxed), ROUND.load(Ordering::Relaxed));
        let _ = self.scores.0.send(Box::new(move || {
            if epoch != EPOCH.load(Ordering::Relaxed) || home && round != ROUND.load(Ordering::Relaxed) { return; }
            // Nothing is fetched for Home by itself while someone is moving around or using another app.
            if home && (!window::in_front() || !chosen && now() - TOUCHED.load(Ordering::Relaxed) < 4000) {
                later(move |a| if epoch == EPOCH.load(Ordering::Relaxed) { a.run("resumeScores()") });
                return;
            }
            let text = catalog::feed(&key, now() / 1000).and_then(|url| net::get(&url, 5 << 20).ok().map(|d| catalog::slim(&key, &url, d))).unwrap_or_default();
            let code = format!("boardData({ticket},{},true)", js(&text));
            later(move |a| if epoch == EPOCH.load(Ordering::Relaxed) { a.run(&code) });
        }));
    }
    fn visible(&self, on: bool) {
        if SHOWN.swap(on, Ordering::Relaxed) == on { return; }
        if !on { EPOCH.fetch_add(1, Ordering::Relaxed); }
        self.run(&format!("boardState({on})"));
        if on { self.back(); }
    }
    /// The person came back from another app.
    fn back(&self) {
        self.run("syncSites();myList.visible(true);myList.homeState()");
        self.scan(false);
    }
    fn ask(self: &Rc<Self>, name: &str, args: &Value) -> Value {
        let word = |i: usize| args[i].as_str().unwrap_or("").to_owned();
        let number = |i: usize| args[i].as_f64().filter(|n| n.is_finite()).unwrap_or(0.0) as i64;
        let key = |k: &str, or: &str| Value::from(self.saved.text(k, or));
        let result = |ticket: i64| move |d: &str| format!("myList.result({ticket},{})", js(d));
        match name {
            "ready" => json!({"version": VERSION, "store": STORE, "packaged": store::family().is_some()}),
            "steamArt" => {
                if let Some(enabled) = args[0].as_bool() {
                    self.saved.set("tiles.steam",enabled);
                    if enabled { self.scan(true); }
                }
                self.saved.flag("tiles.steam",false).into()
            }
            "gridKey" => {
                if let Some(v) = args[0].as_str() {
                    if v.is_empty(){ self.saved.set("tiles.grid",false); }
                    return (v.len()<=128 && v.bytes().all(|b| b.is_ascii_alphanumeric() || b"-_".contains(&b)) && super::art::key(Some(v)).is_ok()).into();
                }
                super::art::key(None).is_ok().into()
            }
            "gridAuto" => {
                if let Some(enabled)=args[0].as_bool() {
                    self.saved.set("tiles.grid",enabled);
                    if enabled {self.scan(true)}
                }
                self.saved.flag("tiles.grid",false).into()
            }
            "gridArt" => {
                let id=word(0);
                let Some(name)=self.s.borrow().tiles.iter().find(|t| t["id"]==id)
                    .and_then(|t|t["name"].as_str()).map(str::to_owned) else {return false.into()};
                match args[1].as_str() {
                    Some("reset") => {
                        super::art::reset(&id);
                        self.scan(true);
                    }
                    Some("select") => {
                        let state=self.s.borrow();
                        let Some((current,ticket,tiles))=&state.previews else {return false.into()};
                        if current!=&id || *ticket!=number(2){return false.into()}
                        let Some(tile)=tiles.get(number(3) as usize) else {return false.into()};
                        if !super::art::select(&id,tile){return false.into()}
                        drop(state);
                        self.s.borrow_mut().previews=None;
                        self.scan(true);
                    }
                    Some("preview") => {
                        let Ok(key)=super::art::key(None) else {return false.into()};
                        let ticket=number(2);
                        self.s.borrow_mut().previews=Some((id.clone(),ticket,vec![]));
                        std::thread::spawn(move || {
                            let result=super::art::previews(&id,&name,&key);
                            later(move |a| {
                                let mut state=a.s.borrow_mut();
                                let Some((current,request,tiles))=&mut state.previews else {return};
                                if *current!=id || *request!=ticket {return}
                                let error=match result {
                                    Ok(found)=>{*tiles=found;""}
                                    Err(message)=>message,
                                };
                                let images:Vec<_>=tiles.iter().map(|t|&t["icon"]).collect();
                                let code=format!("Win.preview({ticket},{},{})",json!(images),js(error));
                                drop(state);
                                a.run(&code);
                            });
                        });
                    }
                    _=>return false.into()
                }
                true.into()
            }
            // Every script of the page is there now.
            "loaded" => {
                self.ready.set(true);
                window::post(|| if let Some(a) = app() {
                    a.run("boardState(true)");
                    for m in a.waiting.take() { a.heard(m); }
                });
                Value::Null
            }
            "touched" => {
                TOUCHED.store(now(), Ordering::Relaxed);
                Value::Null
            }
            // My List
            "watchStamp" => if self.saved.get("watch.webEvent").is_null() { 0.into() } else { self.saved.number("watch.webStamp").into() },
            "detectedShows" => Value::from(Value::from(vec![self.saved.get("watch.webEvent")].into_iter().filter(|e| !e.is_null()).collect::<Vec<_>>()).to_string()),
            "webDetection" => {
                self.saved.set("watch.webDetect", args[0] == true);
                if args[0] != true { self.saved.set("watch.webEvent", Value::Null); }
                Value::Null
            }
            "consumeWeb" => {
                if self.saved.number("watch.webStamp") == number(0) { self.saved.set("watch.webEvent", Value::Null); }
                Value::Null
            }
            "profileState" => key("profiles", ""),
            "profileApply" => {
                let (state, titles) = (word(0),word(1));
                if state.len() > 32_000_000 || titles.len() > 16_000_000 { return false.into(); }
                let Ok(profile) = serde_json::from_str::<Value>(&state) else { return false.into() };
                if !profile["active"].is_string() || !serde_json::from_str::<Value>(&titles).is_ok_and(|v|v.is_array()) {return false.into()}
                let mut values = vec![("profiles", state.into()), ("titles", titles.into()), ("profileActive",profile["active"].clone()),
                    ("sourceRevision", (self.saved.number("sourceRevision")+1).into())];
                if args[2] == true {
                    for k in ["watch.visit","watch.snapshot","watch.elapsed","watch.returned","watch.answer","watch.webEvent"] {
                        values.push((k,Value::Null));
                    }
                }
                let before = values.iter().map(|(key,_)| (*key,self.saved.get(key))).collect();
                self.saved.set_many(values);
                if args[2] == true && !self.saved.flush() {
                    self.saved.set_many(before);
                    return false.into();
                }
                true.into()
            }
            "profileReload" => {
                EPOCH.fetch_add(1, Ordering::Relaxed);
                self.ready.set(false);
                later(|a| a.view.go(&format!("{OWN}index.html")));
                Value::Null
            }
            "profileSignIn" => open(super::profiles::SYNC_URL).into(),
            "profileForget" => (!self.s.borrow().profile_busy && super::profiles::forget(&word(0))).into(),
            "profileCloud" => {
                let (op,host,body) = (word(0),word(1),word(2));
                let (slot, nonce) = (word(3),word(4));
                if !super::profiles::valid_slot(&slot) || self.s.borrow().profile_busy || !super::profiles::valid(&op,&host,&body) {return false.into()}
                let session = if op == "sync" {
                    let Some(token) = super::profiles::session(&slot,&host) else {
                        self.run(&format!("CoveProfiles.result('sync',{{error:'Reconnect Google Drive.'}},{})",js(&nonce)));
                        return true.into();
                    };
                    Some(token)
                } else { None };
                self.s.borrow_mut().profile_busy=true;
                std::thread::spawn(move || {
                    let result=super::profiles::request(&op,&host,&body,session.as_deref());
                    later(move |a| {
                        a.s.borrow_mut().profile_busy=false;
                        let result=if op=="claim" {
                            let expected=serde_json::from_str::<Value>(&body).unwrap_or(Value::Null);
                            super::profiles::claim(&slot,&host,expected["owner"].as_str().unwrap_or(""),result)
                        } else {result};
                        a.run(&format!("CoveProfiles.result({},{},{})",js(&op),result,js(&nonce)));
                    });
                });
                true.into()
            }
            "sourceRevision" => self.saved.number("sourceRevision").into(),
            "library" => key("titles", "[]"),
            "saveLibrary" => {
                self.saved.set("titles", word(0));
                Value::Null
            }
            "returnVisit" => self.returned(false).into(),
            "liveReturnVisit" => self.returned(true).into(),
            "openTitle" => {
                let (url, focus) = (word(0), serde_json::from_str::<Value>(&word(2)).unwrap_or(Value::Null));
                if address::web(&url) {
                    let (s, e) = (focus["season"].as_i64().unwrap_or(0), focus["episode"].as_i64().unwrap_or(0));
                    let track = s > 0 && focus["id"].as_str().is_some_and(catalog::valid);
                    self.browse(&url, &word(1), s, e, focus["counts"].clone(), track.then_some(focus), serde_json::from_str(&word(3)).unwrap_or(Value::Null));
                }
                Value::Null
            }
            "browseSource" => {
                let pin = word(2);
                let url = self.list("sites").iter().find(|t| !pin.is_empty() && t["id"] == pin.as_str()).and_then(|t| t["url"].as_str().map(str::to_owned));
                if catalog::valid(&word(0)) && !to_player(&json!({"op": "source", "id": word(0), "url": url})) { self.run("Win.getPlayer()"); }
                Value::Null
            }
            "listURL" => address::web(&word(0)).into(),
            "setSource" => {
                let (id, url) = (word(0), word(1));
                if !address::web(&url) { return false.into(); }
                let mut all = self.list("titles");
                let Some(t) = all.iter_mut().find(|t| t["id"] == id.as_str()).and_then(Value::as_object_mut) else { return false.into() };
                if t.contains_key("preferred") || t.get("url").and_then(Value::as_str) != Some(&url) {
                    for k in ["matches", "detected", "app"] { t.remove(k); }
                    t.insert("sourceChanged".into(), now().into());
                }
                t.remove("preferred");
                t.insert("url".into(), url.into());
                t.insert("updated".into(), now().into());
                self.saved.set("titles", Value::from(all).to_string());
                self.saved.set("sourceRevision", self.saved.number("sourceRevision") + 1);
                self.back();
                true.into()
            }
            "subscriptions" => {
                let (kind, id) = (word(1), word(2));
                if catalog::valid(&id) && matches!(kind.as_str(), "series" | "movie") {
                    let more = if kind == "series" { format!(":{}:{}", number(3).max(1), number(4).max(1)) } else { String::new() };
                    self.titles.page(move || fetch(&format!("https://watchhub.strem.io/stream/{kind}/{id}{more}.json"), 256_000, strem).ok().and_then(|d| catalog::offers(&d)).unwrap_or_default(), result(number(0)));
                }
                Value::Null
            }
            "listFetch" => {
                let (kind, id, query) = (word(1), word(2), word(3));
                self.titles.page(move || {
                    let limit = if id.is_empty() { 300_000 } else { 3_500_000 };
                    catalog::address(&kind, &id, &query).and_then(|u| fetch(&u, limit, strem).ok()).and_then(|d| catalog::parse(&kind, &id, &d)).unwrap_or_default()
                }, result(number(0)));
                Value::Null
            }
            "listImage" | "cachedCover" => {
                let (id, wide, only) = (word(1), args[2] == true, name == "cachedCover");
                if catalog::valid(&id) {
                    self.art.page(move || if only { std::fs::read(cover(&id, false)).ok() } else { list_art(&id, wide) }.map(|d| STANDARD.encode(d)).unwrap_or_default(), result(number(0)));
                }
                Value::Null
            }
            "openSubscription" | "disneyOpen" => {
                let (app, link) = if name == "disneyOpen" { ("com.disney.disneyplus".into(), word(0)) } else { (word(0), word(1)) };
                // A title's own page opens where Windows opens links of that service. Without one, the app itself opens.
                if !(link.starts_with("https://") && address::web(&link) && open(&link)) { self.launch(&app, 0, 0); }
                Value::Null
            }
            "trailer" => {
                let id = word(0);
                if id.len() == 11 && id.bytes().all(|b| b.is_ascii_alphanumeric() || b"_-".contains(&b)) {
                    let url = format!("https://www.youtube.com/watch?v={id}");
                    if !to_player(&json!({"op": "open", "url": url, "label": "Trailer"})) { open(&url); }
                }
                Value::Null
            }
            // Banners
            "poster" => {
                let (url, ticket) = (word(0), number(1));
                if catalog::poster(&url) {
                    self.posters.page(move || banner_art(&url).map(|d| STANDARD.encode(d)).unwrap_or_default(), move |d| format!("posterReady({ticket},'{d}')"));
                }
                Value::Null
            }
            "board" => key("board", "{}"),
            "saveBoard" => {
                if word(0).len() < 2_000_000 { self.saved.set("board", word(0)); }
                Value::Null
            }
            "pauseScores" => {
                ROUND.fetch_add(1, Ordering::Relaxed);
                Value::Null
            }
            "bannerScores" | "homeScores" | "scores" => {
                self.download(word(0), number(1), name != "scores", name == "bannerScores");
                Value::Null
            }
            // Website tiles
            "sites" => key("sites", "[]"),
            "site" => {
                let (id, design) = (word(0), number(1));
                let mut all = self.list("sites");
                if (0..DESIGNS).contains(&design) {
                    if let Some(t) = all.iter_mut().find(|t| t["id"] == id.as_str()) { t["design"] = design.into(); }
                } else if design == -1 {
                    all.retain(|t| t["id"] != id.as_str());
                }
                self.saved.set("sites", Value::from(all).to_string());
                Value::Null
            }
            "savePin" => {
                let (url, label, design) = (word(0), word(1), number(2));
                if address::web(&url) && !label.is_empty() && (0..DESIGNS).contains(&design) {
                    let mut all = self.list("sites");
                    let tile = json!({"id": format!("site:{}", token()), "url": url, "design": design, "name": label, "site": true});
                    match all.iter_mut().find(|t| t["url"] == url.as_str()) {
                        Some(t) => { t["design"] = design.into(); t["name"] = label.into(); }
                        None => all.push(tile),
                    }
                    self.saved.set("sites", Value::from(all).to_string());
                    self.run("syncSites()");
                }
                Value::Null
            }
            "toPlayer" => {
                link::show(link::PLAYER, &json!({"op": "front"}));
                Value::Null
            }
            // Apps and files
            "apps" => Value::from(serde_json::to_string(self.s.borrow().tiles.as_ref()).unwrap_or_else(|_| "[]".into())),
            "appsRevision" => self.s.borrow().revision.into(),
            "files" => Value::from(serde_json::to_string(&self.s.borrow().files).unwrap_or_else(|_| "[]".into())),
            "loadMedia" | "connect" => {
                self.media(name == "connect");
                Value::Null
            }
            "launch" => {
                self.launch(&word(0), number(1), number(2));
                Value::Null
            }
            "read" => key("prefs", "{}"),
            "save" => {
                self.saved.set("prefs", word(0));
                Value::Null
            }
            // This PC
            "isFull" => window::is_full().into(),
            "full" => {
                self.full(!window::is_full());
                Value::Null
            }
            "startup" => {
                // Windows may take a moment, and may ask the person.
                let set = args[0].as_bool();
                std::thread::spawn(move || {
                    let done = set.is_none_or(startup::set);
                    let on = startup::on();
                    later(move |a| a.run(&format!("Win.startup({on},{done})")));
                });
                Value::Null
            }
            "settings" => {
                let page = word(0);
                open(&format!("ms-settings:{}", if page.bytes().all(|b| b.is_ascii_lowercase() || b == b'-') { page.as_str() } else { "" }));
                Value::Null
            }
            "searchStore" => {
                store::search(&word(0));
                Value::Null
            }
            "exit" => {
                window::close();
                Value::Null
            }
            "about" => release_notes("Cove").into(),
            "saver" => {
                let on = args[0] == true;
                {
                    let mut s = self.s.borrow_mut();
                    s.saver = on;
                    s.album = args[1].as_str().map(|a| (a.to_owned(), args[2] == true));
                }
                // Keeps the display on for the first part of the slideshow. After that Windows' own setting counts.
                unsafe { SetThreadExecutionState(if on { ES_CONTINUOUS | ES_DISPLAY_REQUIRED } else { ES_CONTINUOUS }); }
                Value::Null
            }
            "albums" => {
                std::thread::spawn(|| {
                    let mut names: Vec<String> = apps::files(&FOLDERID_Pictures, &["jpg", "jpeg", "png", "webp"], 20_000).iter().map(|p| folder(p)).collect();
                    names.sort();
                    names.dedup();
                    let code = format!("Win.albums({})", Value::from(names));
                    later(move |a| a.run(&code));
                });
                Value::Null
            }
            // Updates
            "option" => self.saved.get(&format!("update.{}", word(0))),
            "setOption" => {
                self.saved.set(&format!("update.{}", word(0)), args[1].clone());
                Value::Null
            }
            "check" => {
                self.check(args[0] == true);
                Value::Null
            }
            "install" => {
                self.install(&word(0));
                Value::Null
            }
            "storePage" => {
                if let Some(a) = release::app(&word(0)) { store::page(a.package, a.label); }
                Value::Null
            }
            _ => Value::Null,
        }
    }
    fn beta(&self, id: &str) -> bool {
        // Every Windows release is a test release for now, so those are what a new install follows.
        self.saved.get(if id == release::PLAYER { "update.playerBeta" } else { "update.beta" }).as_bool().unwrap_or(true)
    }
    /// Looks for newer versions of Cove's installed apps.
    fn check(&self, quiet: bool) {
        if STORE {
            store::update(quiet, |words| { let w = words.to_owned(); later(move |a| a.toast(&w)) });
            return;
        }
        self.saved.set("update.checked", now());
        let betas: Vec<bool> = release::APPS.iter().map(|a| self.beta(a.id)).collect();
        std::thread::spawn(move || {
            let found = update::list().map(|all| {
                release::APPS.iter().zip(betas).filter_map(|(a, beta)| {
                    let mine = if a.id == release::HOME { Some(VERSION.to_owned()) } else { version(a) };
                    let r = release::newest(&all, a, beta)?;
                    let new = mine.as_deref().is_some_and(|m| release::newer(&r.version, m));
                    Some(json!({"id": a.id, "label": a.label, "version": r.version, "beta": r.beta, "size": r.size, "installed": mine, "newer": new}))
                }).collect::<Vec<_>>()
            });
            let code = match found {
                Ok(list) => format!("Win.updates({quiet},{},null)", Value::from(list)),
                Err(e) => format!("Win.updates({quiet},[],{})", js(&e)),
            };
            later(move |a| a.run(&code));
        });
    }
    fn install(&self, id: &str) {
        let Some(a) = release::app(id).filter(|_| !STORE) else { return };
        if self.s.borrow().installing { self.toast("An install is already in progress."); return; }
        self.s.borrow_mut().installing = true;
        let beta = self.beta(id);
        std::thread::spawn(move || {
            let done = update::find(a, beta).and_then(|r| r.ok_or(format!("{} has no Windows release yet.", a.label))).and_then(|r| {
                if version(a).is_some_and(|old| release::newer(&old, &r.version) || (a.game && !release::newer(&r.version,&old))) {
                    return Err(format!("{} is already up to date.",a.label));
                }
                update::download("Home", a, &r, move |n| later(move |h| h.run(&format!("Win.progress({},{n})", js(a.label))))).and_then(|f| {
                    if a.game {
                        later(move |h| h.run(&format!("Win.progress({},101)",js(a.label))));
                        update::install_game(&f,a,&r.version)?;
                    }
                    Ok((f,r.version))
                })
            });
            later(move |h| {
                h.s.borrow_mut().installing = false;
                match done {
                Ok((f, version)) => {
                    h.run("Win.progress('',100)");
                    if a.game {
                        h.scan(true);
                        h.toast(&format!("{} {} installed.",a.label,version));
                    } else if !update::install(&f, a, &version) {
                        h.toast("Windows could not open the installer.");
                    } else if a.id == release::HOME {
                        window::close();
                    }
                }
                Err(e) => h.run(&format!("Win.progress('',100);toast({})", js(&e))),
                }
            });
        });
    }
    fn pad(&self, press: pad::Press, sony: bool) {
        use gilrs::Button::*;
        use pad::Press::*;
        TOUCHED.store(now(), Ordering::Relaxed);
        let code = match press {
            Arrow(k) => format!("press({k})"),
            Down(South) => "press(96)".into(),
            Up(South) => "releaseOK()".into(),
            Down(East) => "press(97)".into(),
            Down(West) => "press(99)".into(),
            Down(Start) => "press(82)".into(),
            Down(North) => "shortcutInput(2)".into(),
            Down(LeftThumb) => "if(Keys.on)Keys.key(\'shift\')".into(),
            Down(LeftTrigger) => "shortcutInput(-1)".into(),
            Down(RightTrigger) => "shortcutInput(1)".into(),
            Gone => {
                self.run("cancelOK()");
                return;
            }
            _ => return,
        };
        self.run(&format!("inputDevice('{}');Win.pad({sony});{code}", if sony { "ps" } else { "pad" }));
    }
}
fn strem(host: &str) -> bool {
    host.ends_with(".strem.io")
}
/// The version of one of Cove's other apps, as its installer wrote it down.
pub(super) fn version(a: &release::App) -> Option<String> {
    super::installed(a)?;
    apps::registry(windows::Win32::System::Registry::HKEY_CURRENT_USER, &format!("Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{}", a.file), "DisplayVersion").filter(|v| release::version(v).is_some())
}

struct Events;
impl window::Events for Events {
    fn resized(&self) {
        if let Some(a) = app() { a.layout(); }
    }
    fn active(&self, on: bool) {
        let Some(a) = app() else { return };
        a.run(&format!("sportFocus({on});CoveProfiles.focus({on})"));
        if on {
            a.view.focus();
            a.back();
        }
    }
    fn minimized(&self, on: bool) {
        if let Some(a) = app() { a.visible(!on); }
    }
    fn closing(&self) {
        let Some(a) = app() else { return };
        a.saved.flush();
        a.view.close();
        APP.with(|x| x.borrow_mut().take());
    }
}

pub fn main() -> Result<()> {
    let first = link::argument();
    if link::show(link::HOME, &first.clone().unwrap_or_else(|| json!({"op": "show"}))) {
        return Ok(());
    }
    if !STORE { update::startup("Home"); }
    let hwnd = window::create(&window::Look { class: window::HOME_CLASS, title: "Cove", back: 0 })?;
    let folder = data("Home");
    let saved = Arc::new(Prefs::open(folder.join("settings.json")));
    if saved.flag("full", true) { window::full(hwnd, true); }
    window::maximize(hwnd);
    let env = environment(&folder.join("Browser"), 9331)?;
    let view = View::new(&env, hwnd, 0x260345)?;
    view.plain()?;
    let a = Rc::new(Home { window: hwnd, view, saved, s: RefCell::default(), ready: Cell::new(false), waiting: RefCell::new(first.into_iter().collect()),
        scores: Lane::new(), posters: Lane::new(), titles: Lane::new(), art: Lane::new() });
    APP.with(|x| *x.borrow_mut() = Some(a.clone()));
    a.restore();
    window::listen(Rc::new(Events));
    link::listen(link::HOME, |m| if let Some(a) = app() { a.heard(m) });
    a.view.share("cove", Rc::new(|name, given| {
        let Some(a) = app() else { return String::new() };
        a.ask(name, &serde_json::from_str(given).unwrap_or(Value::Null)).to_string()
    }))?;
    a.view.serve(|r| serve(&r.url))?;
    unsafe {
        let mut token = 0;
        // This window only ever shows Cove's own page.
        a.view.web.add_NavigationStarting(&NavigationStartingEventHandler::create(Box::new(|_, args| {
            if let Some(args) = args {
                if super::view::taken(|t| args.Uri(t)) != format!("{OWN}index.html") { args.SetCancel(true)?; }
            }
            Ok(())
        })), &mut token)?;
        a.view.web.add_NewWindowRequested(&NewWindowRequestedEventHandler::create(Box::new(|_, args| {
            if let Some(args) = args { args.SetHandled(true)?; }
            Ok(())
        })), &mut token)?;
        a.view.web.add_ProcessFailed(&ProcessFailedEventHandler::create(Box::new(|_, args| {
            let mut kind = COREWEBVIEW2_PROCESS_FAILED_KIND::default();
            if let Some(args) = args { args.ProcessFailedKind(&mut kind)?; }
            if kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED { later(|a| a.view.go(&format!("{OWN}index.html"))); }
            Ok(())
        })), &mut token)?;
    }
    a.layout();
    a.view.go(&format!("{OWN}index.html"));
    a.scan(true);
    pad::start("Home", |p, sony| later(move |a| a.pad(p, sony)));
    let due = a.saved.flag("update.auto", true) && now() - a.saved.number("update.checked") > 20 * 3_600_000;
    if due {
        std::thread::spawn(|| {
            std::thread::sleep(std::time::Duration::from_secs(12));
            later(|a| a.check(true));
        });
    }

    drop(a);
    window::run();
    Ok(())
}
