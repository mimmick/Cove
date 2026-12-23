//! Copies only the fields that board.js, sports.js and cinema.js read, so the
//! WebView parses a small document on its UI thread instead of megabytes.
use serde::de::{DeserializeSeed, Deserializer, IgnoredAny, MapAccess, SeqAccess, Visitor};
use std::fmt;

type Fields = &'static [(&'static str, Shape)];
#[derive(Clone, Copy)]
struct Shape(Fields);

const LEAF: Shape = Shape(&[]);
const LOGOS: Shape = Shape(&[("href", LEAF)]);
const STATUS: Shape = Shape(&[
    ("displayClock", LEAF),
    ("type", Shape(&[
        ("completed", LEAF), ("state", LEAF), ("name", LEAF),
        ("shortDetail", LEAF), ("detail", LEAF), ("description", LEAF),
    ])),
]);
const TEAM: Shape = Shape(&[
    ("id", LEAF), ("displayName", LEAF), ("shortDisplayName", LEAF), ("abbreviation", LEAF),
    ("color", LEAF), ("logo", LEAF), ("logos", LOGOS), ("recordSummary", LEAF),
]);
const COMPETITIONS: Shape = Shape(&[
    ("status", STATUS),
    ("competitors", Shape(&[
        ("homeAway", LEAF), ("score", Shape(&[("displayValue", LEAF)])),
        ("records", Shape(&[("summary", LEAF)])), ("team", TEAM),
    ])),
]);
/// Scoreboards, single games, team schedules and team lists from ESPN, and one match from TheSportsDB.
const SPORTS: Shape = Shape(&[
    ("event", Shape(&[
        ("strEvent", LEAF), ("strTimestamp", LEAF), ("strStatus", LEAF), ("strPostponed", LEAF),
        ("strSport", LEAF), ("strLeague", LEAF), ("intHomeScore", LEAF), ("intAwayScore", LEAF),
    ])),
    ("team", TEAM),
    ("leagues", Shape(&[("logos", LOGOS)])),
    ("id", LEAF), ("date", LEAF), ("name", LEAF), ("shortName", LEAF),
    ("timeValid", LEAF), ("status", STATUS), ("competitions", COMPETITIONS),
    ("sports", Shape(&[("leagues", Shape(&[("teams", Shape(&[("team", TEAM)]))]))])),
    ("events", Shape(&[
        ("id", LEAF), ("date", LEAF), ("name", LEAF), ("shortName", LEAF),
        ("timeValid", LEAF), ("status", STATUS),
        ("competitions", COMPETITIONS),
    ])),
]);
const CHANNEL: Shape = Shape(&[("name", LEAF), ("country", Shape(&[("code", LEAF)]))]);
const SHOW: Shape = Shape(&[
    ("name", LEAF), ("type", LEAF), ("language", LEAF), ("weight", LEAF),
    ("webChannel", CHANNEL), ("network", CHANNEL),
    ("image", Shape(&[("medium", LEAF)])),
    ("rating", Shape(&[("average", LEAF)])),
    ("externals", Shape(&[("imdb", LEAF)])),
]);
/// The daily TVmaze schedules, which are top-level arrays. Broadcast ones hold the show directly.
const SCHEDULE: Shape = Shape(&[
    ("number", LEAF), ("season", LEAF), ("type", LEAF), ("airdate", LEAF),
    ("show", SHOW), ("_embedded", Shape(&[("show", SHOW)])),
]);

struct Copy<'a> {
    shape: Shape,
    out: &'a mut String,
}

fn quote(out: &mut String, text: &str) {
    out.push_str(&serde_json::Value::from(text).to_string());
}

impl<'de> DeserializeSeed<'de> for Copy<'_> {
    type Value = ();
    fn deserialize<D: Deserializer<'de>>(self, input: D) -> Result<(), D::Error> {
        input.deserialize_any(self)
    }
}

impl<'de> Visitor<'de> for Copy<'_> {
    type Value = ();
    fn expecting(&self, f: &mut fmt::Formatter) -> fmt::Result {
        f.write_str("JSON")
    }
    fn visit_unit<E>(self) -> Result<(), E> {
        self.out.push_str("null");
        Ok(())
    }
    fn visit_bool<E>(self, v: bool) -> Result<(), E> {
        self.out.push_str(if v { "true" } else { "false" });
        Ok(())
    }
    fn visit_i64<E>(self, v: i64) -> Result<(), E> {
        self.out.push_str(&v.to_string());
        Ok(())
    }
    fn visit_u64<E>(self, v: u64) -> Result<(), E> {
        self.out.push_str(&v.to_string());
        Ok(())
    }
    fn visit_f64<E>(self, v: f64) -> Result<(), E> {
        self.out.push_str(&serde_json::Value::from(v).to_string());
        Ok(())
    }
    fn visit_str<E>(self, v: &str) -> Result<(), E> {
        quote(self.out, v);
        Ok(())
    }
    fn visit_seq<A: SeqAccess<'de>>(self, mut seq: A) -> Result<(), A::Error> {
        self.out.push('[');
        loop {
            let before = self.out.len();
            if before > 0 && !self.out.ends_with('[') {
                self.out.push(',');
            }
            if seq.next_element_seed(Copy { shape: self.shape, out: self.out })?.is_none() {
                self.out.truncate(before);
                break;
            }
        }
        self.out.push(']');
        Ok(())
    }
    fn visit_map<A: MapAccess<'de>>(self, mut map: A) -> Result<(), A::Error> {
        self.out.push('{');
        let mut first = true;
        while let Some(key) = map.next_key::<std::borrow::Cow<str>>()? {
            let Some((name, shape)) = self.shape.0.iter().find(|(n, _)| *n == key) else {
                map.next_value::<IgnoredAny>()?;
                continue;
            };
            if !first {
                self.out.push(',');
            }
            first = false;
            quote(self.out, name);
            self.out.push(':');
            map.next_value_seed(Copy { shape: *shape, out: self.out })?;
        }
        self.out.push('}');
        Ok(())
    }
}

pub fn slim(data: &[u8]) -> Option<String> {
    let shape = match data.iter().find(|b| !b.is_ascii_whitespace())? {
        b'{' => SPORTS,
        b'[' => SCHEDULE,
        _ => return None,
    };
    let mut out = String::with_capacity(data.len() / 16 + 256);
    let mut input = serde_json::Deserializer::from_slice(data);
    Copy { shape, out: &mut out }.deserialize(&mut input).ok()?;
    input.end().ok()?;
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::slim;

    #[test]
    fn keeps_only_fields_the_page_reads() {
        let input = br#" {"leagues":[{"logos":[{"href":"l.png","w":5}],"x":1}],"season":{"y":[1,{"events":2}]},
            "events":[{"id":"1","date":"d","links":[{}],"timeValid":false,"competitions":[{"venue":{},"competitors":[
            {"score":{"displayValue":"3","value":3.0},"team":{"logo":"a","venue":1}},{"score":"4","records":[]}]}]},{}]}"#;
        assert_eq!(slim(input).unwrap(), concat!(
            r#"{"leagues":[{"logos":[{"href":"l.png"}]}],"events":[{"id":"1","date":"d","timeValid":false,"competitions":[{"competitors":["#,
            r#"{"score":{"displayValue":"3"},"team":{"logo":"a"}},{"score":"4","records":[]}]}]},{}]}"#));
    }

    #[test]
    fn schedule_is_an_array() {
        let input = r#"[{"number":2,"url":"u","_embedded":{"show":{"name":"Caf\u00e9 \"x\"","rating":{"average":7.5},"webChannel":null}}}]"#;
        assert_eq!(slim(input.as_bytes()).unwrap(),
            r#"[{"number":2,"_embedded":{"show":{"name":"Café \"x\"","rating":{"average":7.5},"webChannel":null}}}]"#);
    }

    #[test]
    fn leaves_other_documents_to_java() {
        for bad in [&b"<html>"[..], b"", b"{\"events\":[", b"{} x", b"[\"\\ud800\"]"] {
            assert!(slim(bad).is_none());
        }
    }
}
