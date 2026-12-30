//! Asks what is playing, as the TV version does. Works out when to ask, and keeps the answers for My List.
use super::*;
use crate::episode::{self, follows, label, Change, Found, Guide, Label, Reason, Shelf};

/// How long a page has to settle after a change, and its scripts to answer.
const SETTLE: Duration = Duration::from_millis(5000);
const REPLY: Duration = Duration::from_millis(1200);

#[derive(Default)]
pub struct Asking {
    pub change: Change,
    /// Only for a title opened from My List that came with its episodes.
    enabled: bool,
    names: String,
    original: String,
    shelf: String,
    placed: bool,
    /// The show and episode that this page was opened for.
    opened: String,
    pub ignored: bool,
    pub quiet: bool,
    pub declined: bool,
    pub steps: i64,
    settled: String,
    asked: bool,
    clues: Option<Vec<String>>,
    read: Option<((i64, i64), Reason)>,
    /// Something other than the title that opened this page: its kind, id and name.
    instead: Option<(String, String, String)>,
    ask: Option<Instant>,
    look: Option<Instant>,
    judge: Option<Instant>,
    /// Height of the open question, or 0.
    pub height: f64,
    pub open: bool,
}
fn code(l: Label) -> Option<(i64, i64)> {
    if let Label::At(s, n) = l { Some((s, n)) } else { None }
}
impl State {
    fn key(&self) -> String {
        format!("{}|{}|{}", self.viewing.media, self.viewing.page, self.url)
    }
    fn show(&self) -> &str { self.shortcut.as_ref().map_or("", |x| &x.1) }
    fn guide(&self) -> Guide { Guide::new(&self.asking.names, self.show(), &self.asking.original) }
    /// Titles from the most to the least exact: the video's, the file's, the page's and the album's.
    fn live(&self) -> [&str; 4] { [&self.viewing.media, &self.viewing.file, &self.viewing.page, &self.viewing.album] }
    fn settle(&mut self) {
        self.asking.settled = self.key();
        self.asking.look = None;
        self.asking.judge = None;
        self.asking.clues = None;
    }
    pub fn watched(&self) -> i64 { self.viewing.watched(Instant::now()).as_millis() as i64 }
    fn late_key(&self, s: i64, n: i64) -> String { format!("{}|{s}|{n}", self.shortcut.as_ref().map_or("", |x| &x.0)) }
    /// The last place that playback got to, before something changes.
    pub fn note(&mut self) {
        if self.clock.duration <= 0.0 { return; }
        let (at, length, watched) = (self.clock.now(), self.clock.duration, self.watched());
        self.viewing.progress(at, length);
        self.asking.change.reached(at, length, watched);
    }
    /// The page or video has another title.
    pub fn changed(&mut self) {
        if self.source.is_some() { return; }
        self.note();
        let now = if self.asking.enabled { self.read() } else {
            let v = &self.viewing;
            match label(&[&v.media, &v.page, &v.file, &v.album]) {
                Label::Uncertain if self.asking.change.linked => code(label(&[&v.media])).or(code(label(&[&v.page]))),
                l => code(l),
            }
        };
        let title = format!("{}|{}", self.viewing.media, self.viewing.page);
        let watched = self.watched();
        self.asking.change.title(now, &title, watched);
        self.asking.ask = Some(Instant::now() + Duration::from_millis(650));
        // Wait for the page to settle, then look once.
        if self.asking.enabled && !self.asking.ignored && self.asking.settled != self.key() {
            self.asking.judge = None;
            self.asking.clues = None;
            self.asking.look = Some(Instant::now() + SETTLE);
        }
    }
    /// The episode the current titles name.
    fn read(&mut self) -> Option<(i64, i64)> {
        if Shelf::new(&self.asking.shelf).named(self.show(), &self.live()).is_some() { return None; }
        let mut g = self.guide();
        match g.check(&self.live(), self.season, self.episode) {
            Found::Other => {
                let at = (g.other.season, g.other.episode);
                self.asking.read = Some((at, Reason::found(&g.other)));
                Some(at)
            }
            Found::Same => Some((self.season, self.episode)),
            _ => None,
        }
    }
    fn why(&self, c: (i64, i64)) -> Reason {
        self.asking.read.as_ref().filter(|r| r.0 == c).map_or_else(|| Reason::titled(c), |r| r.1.clone())
    }
    /// Playback moved, started or stopped.
    pub fn played_at(&mut self, clock: Clock) {
        self.note();
        let (at, length, watched) = (clock.position, clock.duration, self.watched());
        self.clock = clock;
        self.viewing.progress(at, length);
        let before = self.asking.change.restarted();
        self.asking.change.position(at, length, watched);
        if !before && self.asking.change.restarted() { self.changed(); }
    }
    /// The page address changed.
    pub fn moved(&mut self, other: bool) {
        self.note();
        if other { self.asking.change.moved(); }
        if self.asking.change.late() {
            self.asking.change.changed = true;
            self.changed();
        }
    }
    /// Someone set the episode in Cove's own controls.
    pub fn by_hand(&mut self) {
        self.asking.steps = 0;
        self.asking.declined = false;
        self.asking.change = Change::default();
        if self.visit.is_some() { self.asking.change.start(self.season, self.episode); }
        self.settle();
    }
    fn choose(&mut self, s: i64, n: i64) {
        self.season = s.clamp(1, 999);
        self.episode = n.clamp(1, 9999);
        self.manual = true;
        self.asking.steps = 0;
        self.asking.declined = false;
    }
    fn next(&mut self) {
        self.asking.steps += 1;
        self.asking.declined = false;
        if self.manual || self.asking.change.linked {
            let last = self.counts[self.season.to_string()].as_i64().unwrap_or(9999);
            let (s, n) = if self.episode >= last { (self.season + 1, 1) } else { (self.season, self.episode + 1) };
            self.choose(s, n);
        }
    }
    /// Without an episode from My List, the titles say which one it is.
    pub fn detected(&self) -> (i64, i64) {
        if self.visit.is_some() || self.manual { return (self.season, self.episode); }
        let v = &self.viewing;
        code(label(&[&v.media, &v.page, &v.file, &v.album])).unwrap_or((self.season, self.episode))
    }
    pub fn answer(&self) -> Value {
        self.asking.instead.as_ref().map_or(Value::Null, |(kind, id, name)| json!({"kind": kind, "id": id, "name": name, "s": self.season, "n": self.episode}))
    }
    fn mark(&self) -> String {
        let (source, name) = self.shortcut.as_ref().map_or(("", ""), |x| (&x.0, &x.1));
        episode::mark(name, source, &self.viewing.page, &self.url)
    }
}
impl Player {
    /// Cove opened a title from My List.
    pub fn follow(&self, clues: &Value) {
        let mut s = self.s.borrow_mut();
        if s.visit.is_none() { return; }
        let (season, episode) = (s.season, s.episode);
        s.asking.change.start(season, episode);
        s.asking.opened = s.late_key(season, episode);
        if s.asking.opened == self.saved.text("late", "") { s.asking.change.resumed_late(); }
        let word = |k: &str| clues[k].as_str().unwrap_or("").to_owned();
        s.asking.names = word("names");
        s.asking.original = word("original");
        s.asking.shelf = word("shelf");
        s.asking.placed = clues["placed"] == true;
        s.asking.enabled = season > 0 && episode > 0 && clues.is_object();
    }
    /// Remembers whether the open episode was left near its end.
    pub fn save_late(&self) {
        let s = self.s.borrow();
        if s.visit.is_none() || !s.asking.change.linked || s.clock.duration <= 0.0 || s.asking.instead.is_some() { return; }
        let key = s.late_key(s.season, s.episode);
        if s.asking.change.late() && s.asking.steps == 0 {
            self.saved.set("late", key);
        } else if s.asking.opened == self.saved.text("late", "") {
            self.saved.set("late", Value::Null);
        }
    }
    /// A question may only interrupt real playback in front of the person.
    fn can_ask(&self) -> bool {
        let s = self.s.borrow();
        window::in_front() && s.video.is_some() && s.playing && s.source.is_none() && !s.asking.open && !self.typing.open() && s.panel == 0.0 && !s.asking.ignored
            && (s.clock.duration == 0.0 || s.clock.duration >= 120.0)
    }
    /// Runs what is due. Nothing here looks at the page unless its title or playback changed.
    pub fn ask_due(&self) {
        let due = |t: &mut Option<Instant>| if t.is_some_and(|t| t <= Instant::now()) { *t = None; true } else { false };
        let (ask, look, judge) = {
            let Ok(mut s) = self.s.try_borrow_mut() else { return };
            (due(&mut s.asking.ask), due(&mut s.asking.look), due(&mut s.asking.judge))
        };
        if ask && self.can_ask() { self.ask_next(); }
        if look && self.can_ask() { self.look(); }
        if judge { self.judge(); }
    }
    fn ask_next(&self) {
        let mut s = self.s.borrow_mut();
        let watched = s.watched();
        let Some(found) = s.asking.change.take(watched) else { return };
        let now = (s.season, s.episode);
        let q = match found {
            Some(c) if s.asking.enabled && !follows(now, c) => {
                // A jump, not the following episode. Say which one it is.
                if c == now { return; }
                json!({"kind": "match", "s": c.0, "n": c.1, "title": s.guide().name(c.0, c.1), "why": s.why(c).json()})
            }
            Some(c) => json!({"kind": "next", "code": format!("S{} E{}", c.0, c.1), "why": s.why(c).json()}),
            None => json!({"kind": "next", "code": "", "why": Reason::began(s.asking.change.cause).json()}),
        };
        drop(s);
        self.ask(q);
    }
    fn look(&self) {
        let mut s = self.s.borrow_mut();
        if !s.asking.enabled || s.asking.settled == s.key() { return; }
        if let Some((row, from)) = Shelf::new(&s.asking.shelf).named(s.show(), &s.live()) {
            s.settle();
            drop(s);
            self.ask(json!({"kind": "still", "row": row, "why": Reason::other(from).json()}));
            return;
        }
        let mut g = s.guide();
        match g.check(&s.live(), s.season, s.episode) {
            Found::Same => s.settle(),
            Found::Other => {
                s.settle();
                drop(s);
                self.ask(json!({"kind": "match", "s": g.other.season, "n": g.other.episode, "title": g.other.title, "why": Reason::found(&g.other).json()}));
            }
            _ => {
                s.asking.clues = Some(Vec::new());
                s.asking.judge = Some(Instant::now() + REPLY);
                let mut to: Vec<String> = s.lines.iter().filter(|l| l.1.name == "coveplayer").map(|l| l.0.clone()).collect();
                to.extend(s.video.clone());
                drop(s);
                for id in to { self.send(&id, json!({"op": "clues"})); }
            }
        }
    }
    /// Labels that a page's scripts read.
    pub fn clues(&self, list: &Value) {
        let mut s = self.s.borrow_mut();
        let Some(all) = &mut s.asking.clues else { return };
        for c in list.as_array().into_iter().flatten().filter_map(|c| c.as_str()) {
            if all.len() < 48 && (3..=700).contains(&c.len()) && c.starts_with(['A', 'a', 'b', 'c']) && !all.iter().any(|x| x == c) { all.push(c.into()); }
        }
    }
    fn judge(&self) {
        let ready = self.can_ask();
        let mut s = self.s.borrow_mut();
        let Some(clues) = s.asking.clues.take() else { return };
        if !ready { return; }
        let mut g = s.guide();
        let found = g.judge(&s.live(), &clues, s.season, s.episode);
        s.settle();
        let known = self.known(&s.mark());
        let q = match found {
            Found::Same => return,
            Found::Other => json!({"kind": "match", "s": g.other.season, "n": g.other.episode, "title": g.other.title, "why": Reason::found(&g.other).json()}),
            _ if found == Found::Title || known => {
                if s.asking.placed { return; }
                json!({"kind": "pick", "why": Reason::unplaced(found != Found::Title).json()})
            }
            _ if s.asking.asked => return,
            _ => {
                s.asking.asked = true;
                json!({"kind": "still", "row": -1, "why": Reason::unnamed().json()})
            }
        };
        drop(s);
        self.ask(q);
    }
    /// A page that never names the show is confirmed once, then recognized by its title and address.
    fn known(&self, mark: &str) -> bool { self.saved.text("knownPages", "").split(' ').any(|m| m == mark) }

    fn ask(&self, mut q: Value) {
        let r = window::size(self.window);
        let width = (f64::from(r.right) / window::scale(self.window) * 0.9).min(580.0).floor();
        {
            let mut s = self.s.borrow_mut();
            s.asking.open = true;
            q["show"] = s.show().into();
            q["season"] = s.season.into();
            q["episode"] = s.episode.into();
            q["counts"] = s.counts.clone();
            q["shelf"] = Shelf::new(&s.asking.shelf).json();
            q["enabled"] = s.asking.enabled.into();
            q["placed"] = s.asking.placed.into();
            q["suggestion"] = episode::suggestion(if s.viewing.media.is_empty() { &s.viewing.page } else { &s.viewing.media }).into();
        }
        q["auto"] = self.saved.flag("autoNext", false).into();
        q["width"] = width.into();
        self.lit.set(self.by_pad.get().is_some());
        q["pad"] = self.by_pad.get().is_some().into();
        q["sony"] = (self.by_pad.get() == Some(true)).into();
        self.media("pause", 0);
        self.cursor.borrow().hide();
        self.strip.hide();
        self.bar.run(&format!("ask({q})"));
    }
    /// The question is gone. Playback goes on.
    fn ask_end(&self, resume: bool) {
        {
            let mut s = self.s.borrow_mut();
            if !s.asking.open { return; }
            s.asking.open = false;
            s.asking.height = 0.0;
            s.settle();
        }
        pad::POINTER.store(!self.nav.get(), Ordering::Relaxed);
        self.expanded.set(false);
        self.layout();
        if resume {
            self.page.focus();
            self.media("play", 0);
        }
        self.paint();
    }
    /// Another page takes over while a question is open.
    pub fn ask_drop(&self) {
        self.keys_drop();
        if self.s.borrow().asking.open {
            self.bar.run("askOff()");
            self.ask_end(false);
        }
    }
    /// The answers, from the question's own page.
    pub fn answered(&self, name: &str, args: &Value) {
        let number = |i: usize| args[i].as_i64().unwrap_or(1);
        let word = |i: usize| args[i].as_str().unwrap_or("").chars().take(256).collect::<String>();
        if !self.s.borrow().asking.open { return; }
        match name {
            "askSize" => {
                self.s.borrow_mut().asking.height = args[0].as_f64().unwrap_or(0.0).clamp(1.0, 4000.0);
                pad::POINTER.store(false, Ordering::Relaxed);
                self.layout();
                self.bar.focus();
            }
            "askNext" => { self.s.borrow_mut().next(); self.report(false); }
            "askSame" => self.s.borrow_mut().asking.declined = true,
            "askQuiet" => self.s.borrow_mut().asking.quiet = true,
            "askKnown" => {
                let mark = self.s.borrow().mark();
                if !self.known(&mark) {
                    let all = self.saved.text("knownPages", "");
                    let mut all: Vec<&str> = all.split(' ').filter(|m| !m.is_empty()).collect();
                    all.push(&mark);
                    // Sixty-four short marks at most.
                    self.saved.set("knownPages", all[all.len().saturating_sub(64)..].join(" "));
                }
            }
            "askSave" => {
                let mut s = self.s.borrow_mut();
                s.choose(number(0), number(1));
                s.asking.placed = true;
                drop(s);
                self.report(false);
            }
            "askIgnore" => {
                let mut s = self.s.borrow_mut();
                s.asking.declined = true;
                s.asking.ignored = true;
            }
            "askInstead" => {
                let mut s = self.s.borrow_mut();
                s.asking.instead = Some((word(0), word(1), word(2)));
                s.asking.enabled = false;
                s.counts = args[3].clone();
                s.choose(number(4), number(5));
                // A movie has no episode.
                if number(4) == 0 { (s.season, s.episode) = (0, 0); }
            }
            "askAuto" => self.saved.set("autoNext", args[0] == true),
            "askDone" => self.ask_end(true),
            _ => {}
        }
    }
}
