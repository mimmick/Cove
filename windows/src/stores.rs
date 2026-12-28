//! Recognize installed games and media conservatively. An unknown app stays in All Apps.
use serde_json::Value;

pub fn media(name: &str, app: &str) -> bool {
    let Some((family, entry)) = app.split_once('!') else { return false };
    if !family.contains('_') || entry.is_empty() { return false; }
    matches!(name.trim().to_ascii_lowercase().as_str(),
        "netflix" | "disney+" | "disney plus" | "prime video" | "prime video for windows" |
        "amazon prime video" | "amazon prime video for windows" | "hulu" | "crunchyroll" |
        "paramount+" | "paramount plus" | "apple tv" | "apple music" | "spotify" | "spotify music" |
        "plex" | "plex for windows" | "plex htpc" | "tubi" | "pluto tv" | "peacock" | "max" |
        "hbo max" | "youtube" | "youtube tv" | "twitch" | "pandora" | "tidal" |
        "amazon music" | "vlc" | "kodi" | "movies & tv" | "films & tv" | "media player")
}

pub fn game_path(path: &str) -> bool {
    let path = path.to_ascii_lowercase().replace('/', "\\");
    if !path.ends_with(".exe") { return false; }
    ["\\gog games\\", "\\gog galaxy\\games\\", "\\ubisoft game launcher\\games\\",
     "\\ea games\\", "\\origin games\\", "\\xboxgames\\", "\\epic games\\",
     "\\steamapps\\common\\"].iter().any(|root| {
        path.split_once(root).is_some_and(|(_,rest)| {
            rest.contains('\\') && !rest.starts_with("launcher\\") && !rest.starts_with("ue_")
                && !rest.starts_with("directxredist\\") && !rest.starts_with("epic online services\\")
        })
    })
}

// Only the store identifier goes into the URI. Never run a manifest's command line.
pub fn epic(v: &Value) -> Option<(&str,&str)> {
    let name = v["DisplayName"].as_str()?.trim();
    let id = v["AppName"].as_str()?;
    if v["bIsIncompleteInstall"] == true || name.is_empty() || id.is_empty() ||
        !id.bytes().all(|b| b.is_ascii_alphanumeric() || b"_-.".contains(&b)) ||
        !v["AppCategories"].as_array()?.iter().any(|c| c=="games") { return None; }
    Some((id,name))
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn media_requires_package_and_exact_name() {
        assert!(media("Netflix","4DF9.Netflix_xyz!App"));
        assert!(!media("Netflix","browser.shortcut"));
        assert!(!media("Netflix helper","Example_xyz!App"));
    }
    #[test]
    fn games_exclude_store_tools() {
        assert!(game_path("D:/GOG Games/Example/game.exe"));
        assert!(game_path("D:/XboxGames/Example/Content/game.exe"));
        assert!(!game_path("C:/Epic Games/Launcher/Portal/launcher.exe"));
        assert!(!game_path("C:/Apps/Notes.exe"));
        let mut game=serde_json::json!({"DisplayName":"Game","AppName":"abc","AppCategories":["games"]});
        assert_eq!(epic(&game),Some(("abc","Game")));
        game["AppName"]="abc?other".into();
        assert!(epic(&game).is_none());
    }
}
