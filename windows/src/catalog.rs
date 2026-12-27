//! Addresses and parsing for the titles in My List and the banners. The same rules as MediaCatalog.java and ScoreFeed.java.
use serde_json::{json, Value};

pub fn valid(id: &str) -> bool {
    id.strip_prefix("tt").is_some_and(|n| (5..=12).contains(&n.len()) && n.bytes().all(|b| b.is_ascii_digit()))
}
pub fn encode(text: &str) -> String {
    text.bytes().map(|b| if b.is_ascii_alphanumeric() || b"-_.~".contains(&b) { (b as char).to_string() } else { format!("%{b:02X}") }).collect()
}
pub fn address(kind: &str, id: &str, query: &str) -> Option<String> {
    if !matches!(kind, "movie" | "series") {
        return None;
    }
    let path = if id.is_empty() && !query.is_empty() && query.chars().count() <= 100 {
        format!("catalog/{kind}/top/search={}", encode(query))
    } else if valid(id) {
        format!("meta/{kind}/{id}")
    } else {
        return None;
    };
    Some(format!("https://v3-cinemeta.strem.io/{path}.json"))
}
fn field(v: &Value, limit: usize) -> String {
    match v {
        Value::String(s) => s.chars().take(limit).collect(),
        Value::Number(n) => n.to_string(),
        _ => String::new(),
    }
}
pub fn parse(kind: &str, id: &str, data: &[u8]) -> Option<String> {
    if !id.is_empty() {
        return covedata::title::parse(kind, id, data);
    }
    let all: Value = serde_json::from_slice(data).ok()?;
    let rows: Vec<Value> = all["metas"].as_array()?.iter().filter_map(|m| {
        let id = m["imdb_id"].as_str().or(m["id"].as_str())?;
        let name = field(&m["name"], 160);
        (valid(id) && m["type"] == kind && !name.is_empty()).then(|| json!({"id": id, "type": kind, "name": name, "year": field(&m["releaseInfo"], 20)}))
    }).take(25).collect();
    Some(Value::from(rows).to_string())
}
/// Which subscriptions list a title.
pub fn offers(data: &[u8]) -> Option<String> {
    let all: Value = serde_json::from_slice(data).ok()?;
    let rows: Vec<Value> = all["streams"].as_array()?.iter()
        .filter(|x| x["title"].as_str().is_some_and(|t| t.split(',').any(|p| p.trim() == "Subscription")))
        .map(|x| json!({"name": x["name"].as_str().unwrap_or(""), "link": x["externalUrl"].as_str().unwrap_or("")})).collect();
    Some(Value::from(rows).to_string())
}

const METACRITIC: &str = "https://www.metacritic.com/news/";
const CHANNELS: [(&str, &str); 13] = [
    ("netflix", "UCWOA1ZGywLbqmigxE4Qlvuw"), ("sony", "UCz97F7dMxBNOfGYu3rx8aCw"), ("prime", "UCQJWtTnAHhEG5w4uN0udnUQ"),
    ("universal", "UCq0OueAsdxH6b8nyAspwViw"), ("paramount", "UCF9imwPMSGz4Vq1NiTWCC7g"), ("disney", "UC_5niPa-d35gg88HaS7RrIw"),
    ("warner", "UCjmJDM5pRKbUlVIzDYYWb6g"), ("marvel", "UCvC4D8onUfXzvjTOM-dBfEA"), ("a24", "UCuPivVjnfNo4mb3Oog_frZg"),
    ("hbomax", "UCx-KWLTKlB83hDI6UKECtJQ"), ("appletv", "UC1Myj674wRVXB9I4c6Hm5zA"), ("neon", "UCpy5dRhZd-JbZP4NsrnLt1w"),
    ("focus", "UCU4SM3j_9TNWaSu8KdGV50g"),
];
/// yyyymmdd from days since 1970.
fn date(days: i64) -> String {
    let z = days + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z.rem_euclid(146_097);
    let yoe = (doe - doe / 1460 + doe / 36_524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let (d, m) = (doy - (153 * mp + 2) / 5 + 1, if mp < 10 { mp + 3 } else { mp - 9 });
    format!("{:04}{m:02}{d:02}", yoe + era * 400 + i64::from(m <= 2))
}
fn digits(s: &str, from: usize, to: usize) -> bool {
    (from..=to).contains(&s.len()) && s.bytes().all(|b| b.is_ascii_digit())
}
fn day(s: &str) -> bool {
    let p: Vec<&str> = s.split('-').collect();
    p.len() == 3 && digits(p[0], 4, 4) && digits(p[1], 2, 2) && digits(p[2], 2, 2)
}
/// Turns a key from the page into one of the known public feeds, or nothing.
pub fn feed(key: &str, now: i64) -> Option<String> {
    let base = "https://site.api.espn.com/apis/site/v2/sports/";
    let (league, arg) = key.split_once(':')?;
    if arg.contains(':') {
        return None;
    }
    if league == "verify" {
        let (when, name) = arg.split_once('/')?;
        if !(when == "any" || day(when)) || !(3..=90).contains(&name.len()) || !name.bytes().all(|b| b.is_ascii_alphanumeric() || b"_.'-".contains(&b)) {
            return None;
        }
        let limit = if when == "any" { String::new() } else { format!("&d={when}") };
        return Some(format!("https://www.thesportsdb.com/api/v1/json/123/searchevents.php?e={}{limit}", name.replace('\'', "%27")));
    }
    if league == "film" {
        let (tomatoes, tv) = ("https://www.rottentomatoes.com/browse/movies_", "https://api.tvmaze.com/schedule");
        return match arg {
            "soon" => Some(format!("{tomatoes}coming_soon/sort:popular")),
            "theaters" => Some(format!("{tomatoes}in_theaters/sort:popular")),
            "home" => Some(format!("{tomatoes}at_home/sort:popular")),
            "calendar" => Some(format!("{METACRITIC}upcoming-movie-release-dates-schedule/")),
            "tvcal" => Some(format!("{METACRITIC}tv-premiere-dates/")),
            _ => {
                if let Some((_, id)) = CHANNELS.iter().find(|(n, _)| *n == arg) {
                    return Some(format!("https://www.youtube.com/feeds/videos.xml?channel_id={id}"));
                }
                let (place, when) = if let Some(d) = arg.strip_prefix("us-") { ("us", d) } else if let Some(d) = arg.strip_prefix("tv-") { ("tv", d) } else { ("", arg) };
                if !day(when) {
                    return None;
                }
                Some(match place {
                    "tv" => format!("{tv}?country=US&date={when}"),
                    "us" => format!("{tv}/web?date={when}&country=US"),
                    _ => format!("{tv}/web?date={when}&country="),
                })
            }
        };
    }
    if matches!(league, "mma/ufc" | "mma/pfl") {
        let rest = arg.strip_prefix("events").or(arg.strip_prefix('*')).unwrap_or(arg);
        if !(rest.is_empty() || digits(rest, 2, 3)) {
            return None;
        }
        // New York dates, close enough at UTC-5.
        let today = (now - 5 * 3600).div_euclid(86_400);
        let ahead = (rest.parse::<i64>().unwrap_or(0) + 1).min(181).max(46);
        return Some(format!("{base}{league}/scoreboard?dates={}-{}", date(today - 3), date(today + ahead)));
    }
    let known = matches!(league, "basketball/nba" | "basketball/wnba" | "basketball/mens-college-basketball" | "basketball/womens-college-basketball"
        | "football/nfl" | "football/college-football" | "hockey/nhl" | "baseball/mlb");
    let soccer = league.strip_prefix("soccer/").is_some_and(|n| {
        (1..=65).contains(&n.len()) && !n.starts_with(['.', '-']) && !n.contains("..") && n.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b"._-".contains(&b))
    });
    if !known && !soccer {
        return None;
    }
    if arg == "teams" {
        return Some(format!("{base}{league}/teams?limit=1000"));
    }
    if arg == "events" {
        return Some(format!("{base}{league}/scoreboard"));
    }
    if let Some(d) = arg.strip_prefix("day").filter(|d| digits(d, 8, 8)) {
        return Some(format!("{base}{league}/scoreboard?dates={d}{}", if league.contains("college") { "&limit=300" } else { "" }));
    }
    if let Some(g) = arg.strip_prefix("game").filter(|g| digits(g, 1, 12)) {
        return Some(format!("{base}{league}/scoreboard/{g}"));
    }
    digits(arg, 1, 12).then(|| format!("{base}{league}/teams/{arg}/schedule{}", if soccer { "?fixture=true" } else { "" }))
}
/// Keeps what the page reads of a feed.
pub fn slim(key: &str, url: &str, data: Vec<u8>) -> String {
    if !key.starts_with("film:") || url.starts_with("https://api.tvmaze.com/") {
        if let Some(small) = covedata::feed::slim(&data) {
            return small;
        }
    }
    let text = String::from_utf8_lossy(&data);
    if !url.starts_with(METACRITIC) {
        return text.into_owned();
    }
    let (Some(start), Some(end)) = (text.find("<h3 class=\"cms-h3\">"), text.rfind("</table>")) else { return String::new() };
    if end < start {
        return String::new();
    }
    // Attributes make up most of the page and are never read, except link targets.
    let mut out = String::new();
    let mut rest = &text[start..end + 8];
    while let Some(at) = rest.find('<') {
        out.push_str(&rest[..at]);
        let Some(close) = rest[at..].find('>') else { break };
        let tag = &rest[at..at + close + 1];
        let name = tag[1..].split([' ', '\n', '\t', '>']).next().unwrap_or("");
        if matches!(name, "table" | "tr" | "td" | "div" | "span" | "strong" | "em" | "p") || tag.starts_with("<a class=\"o-inline-score") {
            out.push('<');
            out.push_str(name);
            out.push('>');
        } else {
            out.push_str(tag);
        }
        rest = &rest[at + close + 1..];
    }
    out + rest
}
/// The picture hosts that banners may use.
pub fn poster(url: &str) -> bool {
    url.len() <= 1000
        && ["https://resizing.flixster.com/", "https://static.tvmaze.com/", "https://i.ytimg.com/", "https://a.espncdn.com/"].iter()
            .any(|h| url.strip_prefix(h).is_some_and(|p| !p.is_empty() && p.bytes().all(|b| b.is_ascii_alphanumeric() || b"_.:/=-".contains(&b))))
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn feeds() {
        let f = |k| feed(k, 1_798_000_000);
        assert_eq!(f("football/nfl:events").unwrap(), "https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard");
        assert_eq!(f("soccer/eng.1:83").unwrap(), "https://site.api.espn.com/apis/site/v2/sports/soccer/eng.1/teams/83/schedule?fixture=true");
        assert_eq!(f("film:us-2026-12-27").unwrap(), "https://api.tvmaze.com/schedule/web?date=2026-12-27&country=US");
        assert!(f("mma/ufc:events").unwrap().contains("dates=20261219-20270206"), "{:?}", f("mma/ufc:events"));
        for bad in ["soccer/..:events", "film:../x", "football/nfl:events:x", "football/nfl:game1/../2", "x:1", "verify:any/a&b=c"] {
            assert_eq!(f(bad), None, "{bad}");
        }
    }
    #[test]
    fn dates() {
        assert_eq!((date(0), date(19_782), date(20_815)), ("19700101".into(), "20240229".into(), "20261228".into()));
    }
    #[test]
    fn titles() {
        assert_eq!(address("movie", "", "a b&c").unwrap(), "https://v3-cinemeta.strem.io/catalog/movie/top/search=a%20b%26c.json");
        assert!(address("movie", "tt1/../x", "").is_none() && address("other", "tt1234567", "").is_none());
        let rows = parse("movie", "", br#"{"metas":[{"id":"tt1234567","type":"movie","name":"A","releaseInfo":"2020"},{"id":"x","type":"movie","name":"B"}]}"#).unwrap();
        assert_eq!(rows, r#"[{"id":"tt1234567","name":"A","type":"movie","year":"2020"}]"#);
        assert_eq!(offers(br#"{"streams":[{"title":"Ads, Subscription","name":"Hulu","externalUrl":"u"},{"title":"Rent","name":"X"}]}"#).unwrap(), r#"[{"link":"u","name":"Hulu"}]"#);
    }
    #[test]
    fn calendars_lose_their_attributes() {
        let page = b"x<h3 class=\"cms-h3\">D</h3><table class=\"q\"><tr a=\"1\"><td><a href=\"/m\">M</a></td></tr></table>y".to_vec();
        assert_eq!(slim("film:calendar", METACRITIC, page), "<h3 class=\"cms-h3\">D</h3><table><tr><td><a href=\"/m\">M</a></td></tr></table>");
    }
    #[test]
    fn posters() {
        assert!(poster("https://i.ytimg.com/vi/a/b.jpg") && !poster("https://i.ytimg.com.evil.com/a") && !poster("https://i.ytimg.com/a?b"));
    }
}
