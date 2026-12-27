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
/// The wide picture Steam already keeps for a game.
pub fn picture(steam: &Path, id: u32) -> Option<PathBuf> {
    let cache = steam.join("appcache/librarycache");
    let old = cache.join(format!("{id}_header.jpg"));
    if old.is_file() {
        return Some(old);
    }
    let dir = cache.join(id.to_string());
    let direct = dir.join("header.jpg");
    if direct.is_file() {
        return Some(direct);
    }
    // Newer versions put each picture in a folder of its own.
    std::fs::read_dir(dir).ok()?.flatten().map(|d| d.path().join("header.jpg")).find(|p| p.is_file())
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
}
