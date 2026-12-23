//! Series and movie details, matching MediaCatalog.parse field for field.
use serde::Deserialize;
use serde_json::{json, Map, Value};
use std::collections::HashSet;

#[derive(Deserialize)]
struct Response {
    meta: Meta,
}
#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
struct Meta {
    #[serde(rename = "imdb_id", default, deserialize_with = "present")]
    imdb_id: Option<Value>,
    #[serde(default)]
    id: Value,
    #[serde(rename = "type", default)]
    kind: Value,
    #[serde(default)]
    name: Value,
    #[serde(default)]
    release_info: Value,
    #[serde(default)]
    released: Value,
    #[serde(default)]
    description: Value,
    #[serde(default)]
    status: Value,
    #[serde(default)]
    runtime: Value,
    #[serde(default)]
    videos: Option<Vec<Video>>,
}
#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
struct Video {
    season: Option<Value>,
    episode: Option<Value>,
    number: Option<Value>,
    #[serde(default)]
    title: Value,
    #[serde(default)]
    name: Value,
    #[serde(default)]
    overview: Value,
    #[serde(default)]
    description: Value,
    runtime: Option<Value>,
    runtime_minutes: Option<Value>,
}

/// Tells an explicit null apart from a missing key, as org.json does.
fn present<'de, D: serde::Deserializer<'de>>(input: D) -> Result<Option<Value>, D::Error> {
    Value::deserialize(input).map(Some)
}

/// JSONObject.isNull and optString, limited in UTF-16 units.
fn field(value: &Value, limit: usize) -> Option<String> {
    let text = match value {
        Value::Null => return Some(String::new()),
        Value::String(s) => s.as_str(),
        Value::Number(n) if !n.is_f64() => return Some(n.to_string()),
        Value::Bool(b) => return Some(b.to_string()),
        _ => return None,
    };
    let mut units = 0;
    let end = text
        .char_indices()
        .find(|(_, c)| {
            units += c.len_utf16();
            units > limit
        })
        .map_or(text.len(), |(i, _)| i);
    Some(text[..end].to_owned())
}

/// JSONObject.optInt, including numbers sent as strings.
fn int(value: &Option<Value>) -> Option<i32> {
    match value.as_ref()? {
        Value::Number(n) => Some(n.as_i64().map_or_else(|| n.as_f64().unwrap_or(0.0) as i32, |v| v as i32)),
        Value::String(s) => s.trim().parse::<f64>().ok().map(|v| v as i32),
        _ => None,
    }
}

/// String.trim removes everything up to and including the space character.
fn trim(text: &str) -> &str {
    text.trim_matches(|c| c <= ' ')
}

fn valid(id: &str) -> bool {
    id.strip_prefix("tt")
        .is_some_and(|n| (5..=12).contains(&n.len()) && n.bytes().all(|b| b.is_ascii_digit()))
}

pub fn parse(kind: &str, id: &str, data: &[u8]) -> Option<String> {
    let m = serde_json::from_slice::<Response>(data).ok()?.meta;
    let found = match &m.imdb_id {
        Some(v) => v.as_str(),
        None => m.id.as_str(),
    }?;
    let name = field(&m.name, 160)?;
    if !valid(id) || found != id || m.kind.as_str() != Some(kind) || name.is_empty() {
        return None;
    }
    let (mut names, mut synopses) = (Map::new(), Map::new());
    let (mut seasons, mut minutes) = (Map::new(), Map::new());
    let mut episodes = HashSet::new();
    let mut budget = 120_000;
    for v in m.videos.unwrap_or_default() {
        let season = int(&v.season).unwrap_or(-1);
        let episode = int(&v.episode).or_else(|| int(&v.number)).unwrap_or(-1);
        if season < 1 || !(1..=99_999).contains(&episode) {
            continue;
        }
        let key = format!("{season}x{episode}");
        let mut label = field(&v.title, 150)?;
        if trim(&label).is_empty() {
            label = field(&v.name, 150)?;
        }
        let label = trim(&label);
        if !label.is_empty() && names.len() < 2500 {
            names.insert(key.clone(), label.into());
        }
        let mut synopsis = field(&v.overview, 480)?;
        if trim(&synopsis).is_empty() {
            synopsis = field(&v.description, 480)?;
        }
        let synopsis = trim(&synopsis);
        let units = synopsis.encode_utf16().count();
        if units > 0 && budget >= units {
            synopses.insert(key.clone(), synopsis.into());
            budget -= units;
        }
        let mut runtime = int(&v.runtime).unwrap_or(0);
        if runtime == 0 {
            runtime = int(&v.runtime_minutes).unwrap_or(0);
        }
        if (1..=360).contains(&runtime) && minutes.len() < 2500 {
            minutes.insert(key, runtime.into());
        }
        episodes.insert((season, episode));
        let last = seasons.entry(season.to_string()).or_insert(0.into());
        if last.as_i64() < Some(episode.into()) {
            *last = episode.into();
        }
    }
    let mut out = json!({
        "id": id, "type": kind, "name": name, "year": field(&m.release_info, 20)?,
        "date": field(&m.released, 10)?, "description": field(&m.description, 1200)?,
        "status": field(&m.status, 35)?, "runtime": field(&m.runtime, 30)?,
        "synopses": synopses, "episodeNames": names, "seasons": seasons, "minutes": minutes,
    });
    if !episodes.is_empty() {
        out["episodeCount"] = episodes.len().into();
    }
    Some(out.to_string())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn get(body: &str) -> Option<Value> {
        parse("series", "tt1234567", body.as_bytes()).map(|s| serde_json::from_str(&s).unwrap())
    }

    #[test]
    fn collects_episodes() {
        let out = get(r#"{"meta":{"id":"tt1234567","type":"series","name":"Show","releaseInfo":"2020-","status":null,"runtime":45,"x":{},
          "videos":[{"season":1,"episode":2,"title":"  Two ","overview":"o","runtime":"30"},{"season":"1","number":3,"name":"Three","runtimeMinutes":400},
          {"season":0,"episode":1,"title":"Special"},{"season":1,"episode":2,"description":"again"}]}}"#).unwrap();
        assert_eq!(out["episodeNames"], json!({"1x2":"Two","1x3":"Three"}));
        assert_eq!(out["synopses"], json!({"1x2":"again"}));
        assert_eq!(out["minutes"], json!({"1x2":30}));
        assert_eq!(out["seasons"], json!({"1":3}));
        assert_eq!((&out["episodeCount"], &out["runtime"], &out["status"], &out["year"]), (&json!(2), &json!("45"), &json!(""), &json!("2020-")));
    }

    #[test]
    fn rejects_mismatches() {
        assert!(get(r#"{"meta":{"id":"tt7654321","type":"series","name":"Show"}}"#).is_none());
        assert!(get(r#"{"meta":{"imdb_id":null,"id":"tt1234567","type":"series","name":"Show"}}"#).is_none());
        assert!(get(r#"{"meta":{"id":"tt1234567","type":"movie","name":"Show"}}"#).is_none());
        assert!(get("{}").is_none());
    }

    #[test]
    fn limits_count_utf16_units() {
        assert_eq!(field(&"é😀b".into(), 2).unwrap(), "é");
        assert_eq!(field(&"é😀b".into(), 3).unwrap(), "é😀");
    }
}
