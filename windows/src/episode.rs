//! Works out which episode is playing. The same rules and words as WatchLabel, EpisodeChange, EpisodeGuide,
//! EpisodeReason and ShelfList in the TV version, so change both together.
use regex::Regex;
use serde_json::{json, Value};
use std::sync::LazyLock;

/// Season and episode.
pub type Code = (i64, i64);
macro_rules! pattern {
    ($name:ident, $text:expr) => {
        static $name: LazyLock<Regex> = LazyLock::new(|| Regex::new($text).expect("a fixed pattern"));
    };
}
pattern!(CODE, r"(?i)\b(?:s(?:eason)?\s*([0-9]{1,3})[\s,:|·–—-]*e(?:p(?:isode)?)?\s*#?([0-9]{1,4})|([0-9]{1,2})x([0-9]{1,3}))\b");
pattern!(PART, r"\s+[-–—~]\s+|[|·•»:/\\()\[\]]");
pattern!(ONLY, r"(?i)\b(?:episode|ep)\s*[.#]?\s*([0-9]{1,4})\b");
pattern!(NOISE, r"^(?:watch|stream|streaming|online|free|hd|full|episodes?|ep|season|s[0-9]{1,3}|e[0-9]{1,4}|s[0-9]{1,3}e[0-9]{1,4}|[0-9]{1,2}x[0-9]{1,3}|[0-9]{3,4}p|[0-9]+)$");
pattern!(CODED, r"^ (?:s[0-9]{1,3} ?e[0-9]{1,4}|[0-9]{1,2}x[0-9]{1,3}|season [0-9]|episode [0-9]|ep [0-9])");
pattern!(PLAIN, r"^ (?:(?:episode|ep|part|chapter|season|volume|special|s|e)(?: [0-9]+)*|tba|tbd|untitled|finale|trailer|[0-9]+) $");
pattern!(LEAD, r"(?i)^\s*(watch|stream)\s+");
pattern!(TAIL, r"(?i)\s+[|–—-]\s+|\s*[:·]\s+|\s+\(?s(?:eason)?\s*[0-9]|\s+[0-9]{1,2}x[0-9]|\s+ep(?:isode)?\s*[0-9]|\s+online\b");
pattern!(PLACE, r"(?i)(?:/(?:season|episode|s|e)?[-_]?[0-9]{1,4}){1,2}/?$");

/// What the titles say together.
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Label {
    Nothing,
    At(i64, i64),
    /// Two titles name different episodes.
    Uncertain,
}
pub fn label(titles: &[&str]) -> Label {
    let mut hit = Label::Nothing;
    for title in titles {
        let text = title.replace(['_', '.'], " ");
        let Some(m) = CODE.captures(&text) else { continue };
        let number = |a: usize, b: usize| m.get(a).or_else(|| m.get(b)).and_then(|x| x.as_str().parse::<i64>().ok()).unwrap_or(0);
        let (s, e) = (number(1, 3), number(2, 4));
        if s == 0 || e == 0 { continue; }
        let next = Label::At(s, e);
        if hit != Label::Nothing && hit != next { return Label::Uncertain; }
        hit = next;
    }
    hit
}
/// A first guess for a show's name, without the site name or episode number.
pub fn suggestion(title: &str) -> String {
    let t = LEAD.replace(title, "");
    let t = TAIL.splitn(&t, 2).next().unwrap_or("").trim();
    if t.chars().count() > 100 { String::new() } else { t.to_owned() }
}
/// A short mark for a page that never names its show: the show, its source and the page without its episode.
pub fn mark(show: &str, source: &str, page: &str, url: &str) -> String {
    let path = PLACE.replace(url.split(['?', '#']).next().unwrap_or(""), "").into_owned();
    let hash = format!("{show}|{source}|{page}|{path}").bytes().fold(0x811c_9dc5u32, |h, b| (h ^ u32::from(b)).wrapping_mul(0x0100_0193));
    format!("{hash:08x}")
}

/// Why a change was noticed: a title named the episode, or the video began again on this page, on a new page or after the last visit.
#[derive(Clone, Copy, PartialEq, Debug, Default)]
pub enum Cause {
    #[default]
    Named,
    Again,
    Moved,
    Left,
}
/// Notices when playback moves on to another episode. Times are milliseconds watched.
pub struct Change {
    stable: Option<Code>,
    current: Option<Code>,
    candidate: Option<Code>,
    previous: String,
    baseline: i64,
    asked: i64,
    near_end: i64,
    restarted: i64,
    pub changed: bool,
    pub linked: bool,
    pub cause: Cause,
    moved: bool,
    left: bool,
}
impl Default for Change {
    fn default() -> Self {
        Change { stable: None, current: None, candidate: None, previous: String::new(), baseline: 0, asked: -1, near_end: -1, restarted: -1, changed: false, linked: false, cause: Cause::Named, moved: false, left: false }
    }
}
pub fn follows(from: Code, to: Code) -> bool {
    from.0 == to.0 && to.1 == from.1 + 1 || to.0 == from.0 + 1 && to.1 == 1
}
impl Change {
    /// The page address changed.
    pub fn moved(&mut self) { self.moved = true; }
    pub fn start(&mut self, s: i64, n: i64) {
        if s > 0 && n > 0 {
            self.linked = true;
            self.stable = Some((s, n));
            self.current = self.stable;
        }
    }
    pub fn title(&mut self, code: Option<Code>, title: &str, watched: i64) {
        if !title.is_empty() {
            if !self.previous.is_empty() && self.previous != title { self.changed = true; }
            self.previous = title.into();
        }
        let Some(c) = code.filter(|c| Some(*c) != self.current) else { return };
        if self.current.is_some_and(|now| self.linked || watched - self.baseline >= 25_000 && follows(now, c)) { self.candidate = code; }
        if self.linked && code == self.stable { self.candidate = None; }
        self.current = code;
        self.baseline = watched;
    }
    /// The last visit to this episode stopped near its end. Some sites show no video until Play.
    pub fn resumed_late(&mut self) {
        if self.linked {
            self.near_end = 0;
            self.restarted = -1;
            self.left = true;
        }
    }
    pub fn late(&self) -> bool { self.near_end >= 0 }
    pub fn restarted(&self) -> bool { self.restarted >= 0 }
    /// Players are quiet while credits run, so note how far playback got before the next change.
    pub fn reached(&mut self, at: f64, length: f64, watched: i64) {
        if length >= 300.0 && at >= length * 0.85 {
            self.near_end = watched;
            self.restarted = -1;
            self.moved = false;
            self.left = false;
        }
    }
    pub fn position(&mut self, at: f64, length: f64, watched: i64) {
        if length < 300.0 || at < 0.0 { return; }
        self.reached(at, length, watched);
        if at >= length * 0.85 { self.changed = false; }
        if self.restarted < 0 && at < 100.0 && self.near_end >= 0 && watched - self.near_end < 120_000 && (self.linked || watched >= 120_000) {
            self.restarted = watched;
        }
    }
    /// Whether to ask now, and the episode that a title named.
    pub fn take(&mut self, watched: i64) -> Option<Option<Code>> {
        if (!self.linked || self.candidate.is_none()) && self.asked >= 0 && watched - self.asked < 25_000 {
            self.candidate = None;
            return None;
        }
        if self.candidate.is_none() && !((self.changed || self.linked) && self.restarted >= 0 && watched - self.restarted < 12_000) { return None; }
        let result = self.candidate.take();
        self.cause = if result.is_some() { Cause::Named } else if self.left { Cause::Left } else if self.moved { Cause::Moved } else { Cause::Again };
        self.moved = false;
        self.left = false;
        self.changed = false;
        self.stable = self.current;
        self.asked = watched;
        self.near_end = -1;
        self.restarted = -1;
        Some(result)
    }
}

/// Lower case words with single spaces around them, so a search only finds whole words.
pub fn flat(text: &str) -> String {
    let nfkd = icu_normalizer::DecomposingNormalizer::new_nfkd();
    let mut b = String::with_capacity(text.len() + 2);
    b.push(' ');
    let space = |b: &mut String| if !b.ends_with(' ') { b.push(' ') };
    for c in text.chars() {
        if !c.is_ascii() && c != '’' {
            for p in nfkd.normalize_iter(std::iter::once(c)) {
                if p.is_alphanumeric() || p > '\u{ffff}' {
                    b.push(p.to_lowercase().next().unwrap_or(p));
                } else if !matches!(p, '\u{300}'..='\u{36f}' | '\u{591}'..='\u{5c7}' | '\u{64b}'..='\u{65f}' | '\u{1ab0}'..='\u{1aff}' | '\u{1dc0}'..='\u{1dff}' | '\u{20d0}'..='\u{20ff}' | '\u{3099}'..='\u{309a}' | '\u{fe20}'..='\u{fe2f}') {
                    space(&mut b);
                }
            }
        } else if c.is_ascii_alphanumeric() {
            b.push(c.to_ascii_lowercase());
        } else if c == '&' {
            space(&mut b);
            b.push_str("and ");
        } else if c != '\'' && c != '’' {
            // Cat's and Cats are the same word.
            space(&mut b);
        }
    }
    space(&mut b);
    b
}
fn size(flat: &str) -> usize { flat.chars().count() }
fn remove(text: &str, key: &str) -> String { if size(key) < 4 { text.into() } else { text.replace(key, " | ") } }
fn quiet(words: &str) -> String {
    words.split(' ').filter(|w| !w.is_empty() && !NOISE.is_match(w)).fold(String::from(" "), |b, w| b + w + " ")
}
/// True when text names this title: anywhere if it is distinctive, otherwise as a part of its own.
pub fn titled(name: &str, text: &str) -> bool {
    let raw = text.replace(['_', '.'], " ");
    let length = size(name).saturating_sub(2);
    if length >= 9 && name.trim().contains(' ') { return flat(&raw).contains(name); }
    length >= 2 && PART.split(&raw).any(|part| {
        let words = flat(part);
        words == name || quiet(&words) == name || words.starts_with(name) && CODED.is_match(&words[name.len() - 1..])
    })
}

#[derive(Clone, Copy, PartialEq, PartialOrd, Debug)]
pub enum Found {
    Nothing,
    /// The show, without its episode.
    Title,
    Same,
    Other,
}
/// What gave another episode away: its name, its number, both, or a number without a season.
#[derive(Clone, Copy, PartialEq, Debug, Default)]
enum Clue {
    #[default]
    Name,
    Code,
    Both,
    Number,
}
#[derive(Clone, Default, Debug)]
pub struct Other {
    pub season: i64,
    pub episode: i64,
    pub title: String,
    clue: Clue,
    /// A different number that stood beside a matching name.
    clash: String,
    spot: char,
}
/// Compares what a page says with the episodes of the My List show that opened it.
#[derive(Default)]
pub struct Guide {
    seasons: Vec<(i64, Vec<String>)>,
    show: String,
    original: String,
    pub other: Other,
}
impl Guide {
    /// `names` holds one record for each season: its number, then every episode title in order, empty when unknown.
    pub fn new(names: &str, show: &str, original: &str) -> Guide {
        let seasons = names.split('\u{1e}').filter_map(|r| {
            let (s, titles) = r.split_once('\u{1f}')?;
            Some((s.parse().ok().filter(|s| *s > 0)?, titles.split('\u{1f}').map(str::to_owned).collect()))
        }).collect();
        Guide { seasons, show: flat(show), original: flat(original), other: Other::default() }
    }
    fn titles(&self, s: i64) -> &[String] { self.seasons.iter().find(|x| x.0 == s).map_or(&[], |x| &x.1) }
    pub fn count(&self, s: i64) -> i64 { self.titles(s).len() as i64 }
    pub fn name(&self, s: i64, n: i64) -> &str {
        usize::try_from(n - 1).ok().and_then(|i| self.titles(s).get(i)).map_or("", |t| t)
    }
    /// The best answer the texts give about season s, episode n. `Other` is in `other`.
    pub fn check(&mut self, texts: &[&str], s: i64, n: i64) -> Found { self.compare(texts, "mfpl", s, n) }
    fn compare(&mut self, texts: &[&str], spots: &str, s: i64, n: i64) -> Found {
        let mut result = Found::Nothing;
        self.other = Other::default();
        for (i, text) in texts.iter().enumerate().filter(|t| !t.1.is_empty()) {
            let (found, mut other) = self.one(text, s, n);
            if found == Found::Same { return found; }
            if result != Found::Other && found > result {
                result = found;
                if found == Found::Other {
                    other.title = self.name(other.season, other.episode).into();
                    other.spot = spots.chars().nth(i).unwrap_or('p');
                    self.other = other;
                }
            }
        }
        result
    }
    /// Titles first, then the labels read from the page, from the most to the least exact.
    pub fn judge(&mut self, titles: &[&str], clues: &[String], s: i64, n: i64) -> Found {
        let mut best = self.check(titles, s, n);
        for rank in ['a', 'b', 'c'] {
            if best >= Found::Same { break; }
            // The page marks the episode chosen in its list with A. It counts the same as a.
            let of: Vec<&String> = clues.iter().filter(|c| c.chars().next().is_some_and(|x| x.to_ascii_lowercase() == rank)).collect();
            let spots: String = of.iter().filter_map(|c| c.chars().next()).collect();
            let texts: Vec<&str> = of.iter().map(|c| &c[1..]).collect();
            let found = self.compare(&texts, &spots, s, n);
            if found > best { best = found; }
        }
        best
    }
    fn one(&self, raw: &str, s: i64, n: i64) -> (Found, Other) {
        let text = raw.replace(['_', '.'], " ");
        let bare = |words: &str| remove(&remove(words, &self.show), &self.original);
        let whole = flat(&text);
        let titled = [&self.show, &self.original].iter().any(|k| size(k) >= 4 && whole.contains(k.as_str()));
        let words = bare(&whole);
        let parts: Vec<String> = PART.split(&text).map(|p| quiet(&bare(&flat(p)).replace(" |", ""))).collect();
        let numbered = matches!(label(&[&text]), Label::At(..));
        let code = match label(&[&text]) {
            Label::At(s, n) => Some((s, n)),
            // Only the episode is given, so take the current season.
            _ => ONLY.captures(&text).and_then(|m| m[1].parse().ok()).filter(|n| *n > 0).map(|n| (s, n)),
        };
        let named = self.search(&words, &parts, s, n);
        if named == Some((s, n)) || code == Some((s, n)) { return (Found::Same, Other::default()); }
        if let Some((season, episode)) = named {
            let agrees = code.is_some_and(|c| c.1 == episode && (c.0 == season || !numbered));
            let clash = code.filter(|_| !agrees).map_or(String::new(), |c| if numbered { format!("S{} E{}", c.0, c.1) } else { format!("episode {}", c.1) });
            return (Found::Other, Other { season, episode, clash, clue: if agrees { Clue::Both } else { Clue::Name }, ..Other::default() });
        }
        if let Some((season, episode)) = code.filter(|c| c.1 <= self.count(c.0)) {
            return (Found::Other, Other { season, episode, clue: if numbered { Clue::Code } else { Clue::Number }, ..Other::default() });
        }
        (if titled { Found::Title } else { Found::Nothing }, Other::default())
    }
    /// The current episode, then one after, one before, two after and so on. Other seasons start at the same number.
    fn search(&self, words: &str, parts: &[String], s: i64, n: i64) -> Option<Code> {
        let mut order: Vec<&(i64, Vec<String>)> = self.seasons.iter().collect();
        order.sort_by_key(|x| if x.0 >= s { (x.0 - s) * 2 - i64::from(x.0 > s) } else { (s - x.0) * 2 });
        let mut best: Option<(String, Code)> = None;
        for (season, titles) in order {
            let total = titles.len() as i64;
            if total < 1 { continue; }
            let middle = n.clamp(1, total);
            for step in 0..=total * 2 {
                let e = middle + if step & 1 == 1 { (step + 1) / 2 } else { -step / 2 };
                if e < 1 || e > total || titles[e as usize - 1].is_empty() { continue; }
                let name = flat(&titles[e as usize - 1]);
                let length = size(&name).saturating_sub(2);
                if length < 3 || PLAIN.is_match(&name) || name == self.show || name == self.original { continue; }
                // A long title may sit anywhere in the text. A short one must stand on its own.
                let seen = if length >= 9 || length >= 7 && name.trim().contains(' ') { words.contains(&name) } else { parts.contains(&name) };
                // "The Storm, Part Two" beats "The Storm". Otherwise the nearest episode wins.
                if !seen || best.as_ref().is_some_and(|(b, _)| name.len() <= b.len() || !name.contains(b.as_str())) { continue; }
                best = Some((name, (*season, e)));
            }
        }
        best.map(|b| b.1)
    }
}

/// Why an episode question appeared. The level says how sure Cove is, and sets the color: 0 a match, 1 a guess, 2 unsure.
#[derive(Clone, PartialEq, Debug)]
pub struct Reason {
    pub level: u8,
    pub text: String,
}
fn place(spot: char) -> &'static str {
    match spot {
        'm' => "Video title",
        'f' => "File name",
        'l' => "Album name",
        'a' => "Web address",
        'A' => "Selected episode",
        'b' => "Page heading",
        _ => "Page title",
    }
}
impl Reason {
    fn new(level: u8, text: impl Into<String>) -> Reason { Reason { level, text: text.into() } }
    pub fn json(&self) -> Value { json!({"level": self.level, "text": self.text}) }
    pub fn found(o: &Other) -> Reason {
        let at = place(o.spot);
        match o.clue {
            Clue::Both => Reason::new(0, format!("{at} matches the name and number")),
            Clue::Name if o.clash.is_empty() => Reason::new(0, format!("{at} matches the episode name")),
            Clue::Name => Reason::new(1, format!("Name matches, but the page says {}", o.clash)),
            Clue::Number => Reason::new(1, format!("Page says episode {}, but no season", o.episode)),
            Clue::Code if o.spot == 'A' => Reason::new(0, format!("S{} E{} is selected on the page", o.season, o.episode)),
            Clue::Code => Reason::new(0, format!("{at} says S{} E{}", o.season, o.episode)),
        }
    }
    pub fn titled(c: Code) -> Reason { Reason::new(0, format!("Title says S{} E{}", c.0, c.1)) }
    pub fn began(cause: Cause) -> Reason {
        Reason::new(1, match cause {
            Cause::Left => "You were near the end last time",
            Cause::Moved => "New page after the last one was ending",
            _ => "The video ended and started over",
        })
    }
    pub fn other(from: usize) -> Reason { Reason::new(0, format!("{} names another show or movie", place("mfpl".chars().nth(from).unwrap_or('p')))) }
    pub fn unnamed() -> Reason { Reason::new(2, "No matching title on this page") }
    pub fn unplaced(known: bool) -> Reason { Reason::new(2, if known { "You confirmed the show, not the episode" } else { "Show found, but not the episode" }) }
}

/// The other titles in My List, one on each line: id, name, season, episode, counts. Season 0 is a movie.
pub struct Shelf(Vec<Vec<String>>);
impl Shelf {
    pub fn new(data: &str) -> Shelf { Shelf(data.split('\n').filter(|r| !r.is_empty()).map(|r| r.split('\t').map(str::to_owned).collect()).collect()) }
    fn part(&self, row: usize, column: usize) -> &str { self.0.get(row).and_then(|r| r.get(column)).map_or("", |s| s) }
    pub fn name(&self, row: usize) -> &str { self.part(row, 1) }
    pub fn json(&self) -> Value {
        (0..self.0.len()).map(|i| {
            let number = |c| self.part(i, c).parse::<i64>().unwrap_or(0).max(0);
            let counts: serde_json::Map<String, Value> = self.part(i, 4).split(',').filter_map(|x| x.split_once(':')).filter_map(|(s, n)| Some((s.to_owned(), n.parse::<i64>().ok()?.into()))).collect();
            json!({"id": self.part(i, 0), "name": self.name(i), "s": number(2), "n": number(3), "counts": counts})
        }).collect()
    }
    /// The one other title that the page clearly names, and which text named it.
    pub fn named(&self, own: &str, texts: &[&str]) -> Option<(usize, usize)> {
        let mine = flat(own);
        let mut hit: Option<(String, usize, usize)> = None;
        for (at, text) in texts.iter().enumerate().filter(|t| !t.1.is_empty()) {
            if titled(&mine, text) { return None; }
            for i in 0..self.0.len() {
                let name = flat(self.name(i));
                if size(&name) <= hit.as_ref().map_or(0, |h| size(&h.0)) || mine.contains(&name) || !titled(&name, text) { continue; }
                hit = Some((name, i, at));
            }
        }
        hit.map(|h| (h.1, h.2))
    }
}

#[cfg(test)]
#[path = "episode_test.rs"]
mod tests;
