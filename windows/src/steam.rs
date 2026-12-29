//! Reads which Steam games are installed from Steam's own files.
use std::path::{Path, PathBuf};

/// The quoted words of a Valve text file, with braces as words of their own.
fn words(text: &str) -> Vec<String> {
    let (mut out, mut chars) = (Vec::new(), text.chars());
    while let Some(c) = chars.next() {
        match c {
            '{' | '}' => out.push(c.to_string()),
            '"' => {
                let mut word = String::new();
                while let Some(c) = chars.next() {
                    match c {
                        '"' => break,
                        '\\' => word.extend(chars.next()),
                        _ => word.push(c),
                    }
                }
                out.push(word);
            }
            _ => {}
        }
    }
    out
}
fn values<'a>(words: &'a [String], key: &'a str) -> impl Iterator<Item = &'a str> {
    words.windows(2).filter(move |w| w[0].eq_ignore_ascii_case(key) && w[1] != "{").map(|w| w[1].as_str())
}
pub fn libraries(steam: &Path) -> Vec<PathBuf> {
    let mut all = vec![steam.to_path_buf()];
    if let Ok(text) = std::fs::read_to_string(steam.join("steamapps/libraryfolders.vdf")) {
        for p in values(&words(&text), "path") {
            let p = PathBuf::from(p);
            if !all.iter().any(|a| a.as_os_str().eq_ignore_ascii_case(p.as_os_str())) {
                all.push(p);
            }
        }
    }
    all
}
/// The id and name of an installed game. Steam's own tools are left out.
pub fn game(manifest: &str) -> Option<(u32, String)> {
    let w = words(manifest);
    let id = values(&w, "appid").next()?.parse().ok()?;
    let name = values(&w, "name").next()?.trim().to_owned();
    let installed = values(&w, "StateFlags").next()?.parse::<u32>().ok()? & 4 != 0;
    let tool = name.starts_with("Steamworks Common") || name.starts_with("Proton ") || name.starts_with("Steam Linux Runtime");
    (installed && !tool && !name.is_empty()).then_some((id, name))
}
pub fn games(steam: &Path) -> Vec<(u32, String)> {
    let mut all = Vec::new();
    for library in libraries(steam) {
        for f in std::fs::read_dir(library.join("steamapps")).into_iter().flatten().flatten() {
            let name = f.file_name().to_string_lossy().into_owned();
            if name.starts_with("appmanifest_") && name.ends_with(".acf") {
                all.extend(std::fs::read_to_string(f.path()).ok().and_then(|t| game(&t)));
            }
        }
    }
    all.sort();
    all.dedup_by_key(|g| g.0);
    all
}
/// Rank the kind of art ahead of the layout. A broken header must not hide a usable capsule.
pub fn pictures(steam: &Path, id: u32) -> Vec<(PathBuf, bool)> {
    let cache = steam.join("appcache/librarycache");
    let dir = cache.join(id.to_string());
    let mut layouts = vec![dir.clone()];
    let mut files = Vec::new();
    for entry in std::fs::read_dir(&dir).into_iter().flatten().flatten() {
        if entry.file_type().is_ok_and(|ty| ty.is_dir()) { layouts.push(entry.path()); }
        else { files.push(entry.path()); }
    }
    layouts.sort();
    files.sort();
    let mut result = Vec::new();
    for stem in ["header","library_header","library_capsule","library_hero","library_600x900","icon","clienticon"] {
        for ext in ["jpg","png"] {
            let name = format!("{stem}.{ext}");
            for path in std::iter::once(cache.join(format!("{id}_{name}"))).chain(layouts.iter().map(|d| d.join(&name))) {
                if path.is_file() { result.push((path, stem.ends_with("icon"))); }
            }
        }
    }
    // Steam also stores small icons using their 40-character content IDs.
    for path in files {
        if path.file_stem().and_then(|s| s.to_str()).is_some_and(|s| s.len()==40 && s.bytes().all(|b| b.is_ascii_hexdigit()))
            && path.extension().is_some_and(|e| e.eq_ignore_ascii_case("jpg") || e.eq_ignore_ascii_case("png")) {
            result.push((path,true));
        }
    }
    result
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn manifests() {
        let m = |flags: &str, name: &str| format!("\"AppState\"\n{{\n\t\"appid\"\t\t\"620\"\n\t\"name\"\t\t\"{name}\"\n\t\"StateFlags\"\t\t\"{flags}\"\n}}");
        assert_eq!(game(&m("4", "Portal \\\"2\\\"")), Some((620, "Portal \"2\"".into())));
        assert_eq!(game(&m("2", "Portal 2")), None);
        assert_eq!(game(&m("4", "Steamworks Common Redistributables")), None);
        assert_eq!(game("nonsense"), None);
        let dir = std::env::temp_dir().join(format!("cove-steam-{}", std::process::id()));
        std::fs::create_dir_all(dir.join("steamapps")).unwrap();
        std::fs::write(dir.join("steamapps/libraryfolders.vdf"), "\"libraryfolders\"{\"0\"{\"path\" \"D:\\\\Games\" \"apps\"{\"1\" \"2\"}}}").unwrap();
        std::fs::write(dir.join("steamapps/appmanifest_620.acf"), m("4", "Portal 2")).unwrap();
        assert_eq!(libraries(&dir)[1], PathBuf::from("D:\\Games"));
        assert_eq!(games(&dir), vec![(620, "Portal 2".into())]);
        std::fs::remove_dir_all(dir).unwrap();
    }
    #[test]
    fn artwork_layouts_and_priority() {
        let root = std::env::temp_dir().join(format!("cove-art-{}",std::process::id()));
        let cache = root.join("appcache/librarycache");
        std::fs::create_dir_all(cache.join("620/hash")).unwrap();
        for stem in ["header","library_header","library_capsule","library_hero","library_600x900"] {
            for ext in ["jpg","png"] {
                for prefix in ["620_","620/","620/hash/"] {
                    let p = cache.join(format!("{prefix}{stem}.{ext}"));
                    std::fs::write(&p,b"fixture").unwrap();
                    assert_eq!(pictures(&root,620), vec![(p.clone(),false)]);
                    std::fs::remove_file(p).unwrap();
                }
            }
        }
        std::fs::write(cache.join("620/hash/header.png"),b"a").unwrap();
        std::fs::write(cache.join("620_library_hero.jpg"),b"b").unwrap();
        std::fs::write(cache.join("620/icon.png"),b"c").unwrap();
        let pics = pictures(&root,620);
        assert!(pics[0].0.ends_with("header.png") && pics[2].1);
        std::fs::remove_dir_all(root).unwrap();
    }
}

pub fn details(id: u32) -> String {
    format!("https://store.steampowered.com/api/appdetails?appids={id}&filters=basic")
}
pub fn header(reply: &serde_json::Value, id: u32) -> Result<Option<&str>, ()> {
    let game = &reply[id.to_string()];
    match game["success"].as_bool() {
        Some(false) => Ok(None),
        Some(true) if game["data"].is_object() => Ok(game["data"]["header_image"].as_str().filter(|s| !s.is_empty())),
        _ => Err(()),
    }
}
pub fn exact_game(reply: &serde_json::Value, name: &str) -> Option<u64> {
    let normalize = |s: &str| s.to_lowercase().chars().filter(|c| c.is_alphanumeric()).collect::<String>();
    let wanted = normalize(name);
    if wanted.is_empty() { return None; }
    let mut ids = reply["data"].as_array()?.iter().filter_map(|item| {
        if normalize(item["name"].as_str()?) == wanted { item["id"].as_u64() } else { None }
    });
    let id = ids.next()?;
    ids.next().is_none().then_some(id)
}
#[test]
fn lookup_schemas() {
    use serde_json::json;
    let data = json!({"620":{"success":true,"data":{"header_image":"https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/620/hash/header.jpg"}}});
    assert!(header(&data,620).unwrap().unwrap().contains("/hash/"));
    assert!(header(&data,621).is_err());
    assert_eq!(header(&json!({"620":{"success":false}}),620),Ok(None));
    let matches = json!({"data":[{"id":3,"name":"Portal 2"},{"id":4,"name":"Portal 20"}]});
    assert_eq!(exact_game(&matches,"PORTAL-2"), Some(3));
    assert_eq!(exact_game(&matches,"Portal"),None);
}
