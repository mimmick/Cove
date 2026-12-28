//! Works out how long something was watched, for My List. The same rules as Viewing.java. Holds titles only, never addresses.
use serde_json::{json, Value};
use std::time::{Duration, Instant};

#[derive(Default)]
pub struct Viewing {
    pub page: String,
    pub media: String,
    pub album: String,
    pub file: String,
    since: Option<Instant>,
    total: Duration,
    session: Duration,
    position: f64,
    duration: f64,
    pending: Option<Value>,
    sent: String,
}
pub fn clean(text: &str) -> String {
    let t = text.trim();
    if t.contains("://") || t.contains("?token=") || t.chars().count() > 250 {
        return String::new();
    }
    t.chars().map(|c| if c.is_control() { ' ' } else { c }).collect::<String>().trim().to_owned()
}
impl Viewing {
    pub fn watched(&self, now: Instant) -> Duration {
        self.session + self.since.map_or(Duration::ZERO, |s| now - s)
    }
    pub fn titled(&mut self, title: &str) {
        self.page = clean(title);
    }
    pub fn located(&mut self, url: &str) {
        let last = url::Url::parse(url).ok().and_then(|u| u.path_segments().and_then(|mut s| s.next_back().map(str::to_owned))).unwrap_or_default();
        let video = [".mp4", ".mkv", ".webm", ".m4v"].iter().any(|e| last.to_ascii_lowercase().ends_with(e));
        self.file = if video { clean(&last.replace("%20", " ")) } else { String::new() };
    }
    pub fn named(&mut self, title: &str, album: &str, now: Instant) {
        let next = clean(title);
        if !self.media.is_empty() && next != self.media {
            let live = self.since.is_some();
            self.stop(now);
            if live {
                self.play(now);
            }
        }
        self.media = next;
        self.album = clean(album);
    }
    pub fn play(&mut self, now: Instant) {
        self.since.get_or_insert(now);
    }
    pub fn progress(&mut self, position: f64, duration: f64) {
        self.position = position;
        self.duration = duration;
    }
    fn key(&self) -> String {
        [&*self.media, &self.page, &self.file, &self.album].join("|")
    }
    pub fn pause(&mut self, now: Instant) {
        let Some(since) = self.since.take() else { return };
        self.total += now - since;
        self.session += now - since;
        // Resuming late in an episode counts the part that was skipped.
        let skipped = if self.total >= Duration::from_secs(3) { self.position } else { 0.0 };
        if self.total.as_secs_f64().max(skipped) < 25.0 || self.duration > 0.0 && self.duration < 90.0 {
            return;
        }
        if self.key() == self.sent && self.position < self.duration * 0.95 {
            return;
        }
        let finished = self.duration >= 90.0 && self.position >= self.duration * 0.95 && self.position <= self.duration + 3.0;
        self.pending = Some(json!({"op": "playback", "media": self.media, "page": self.page, "file": self.file, "album": self.album, "finished": finished}));
    }
    pub fn stop(&mut self, now: Instant) {
        self.pause(now);
        self.total = Duration::ZERO;
        self.position = 0.0;
        self.duration = 0.0;
        self.media.clear();
        self.album.clear();
    }
    /// What Cove should hear about, once.
    pub fn report(&mut self, now: Instant) -> Option<Value> {
        self.pause(now);
        let out = self.pending.take()?;
        self.sent = self.key();
        Some(out)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn reports_real_viewing_once() {
        let t = Instant::now();
        let at = |s| t + Duration::from_secs(s);
        let mut v = Viewing::default();
        v.titled("Show S1 E2 - Site");
        v.play(t);
        v.progress(20.0, 1500.0);
        assert!(v.report(at(10)).is_none());
        v.play(at(10));
        v.progress(60.0, 1500.0);
        let r = v.report(at(60)).unwrap();
        assert_eq!((r["page"].as_str(), r["finished"].as_bool()), (Some("Show S1 E2 - Site"), Some(false)));
        v.play(at(60));
        v.progress(100.0, 1500.0);
        assert!(v.report(at(90)).is_none());
        v.play(at(90));
        v.progress(1450.0, 1500.0);
        assert_eq!(v.report(at(120)).unwrap()["finished"], true);
        assert_eq!(v.watched(at(120)), Duration::from_secs(120));
    }
    #[test]
    fn never_keeps_addresses() {
        assert_eq!(clean("https://a.b/c"), "");
        let mut v = Viewing::default();
        v.located("https://a.b/x/My%20Film.mkv?token=1");
        assert_eq!(v.file, "My Film.mkv");
        v.located("https://a.b/watch");
        assert_eq!(v.file, "");
    }
}
