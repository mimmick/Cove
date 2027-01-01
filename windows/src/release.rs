//! Finds the newest Windows release of each app in the repository's public release list.
//! A TV release may also carry independently versioned Windows installers.
use serde_json::Value;

pub struct App {
    pub id: &'static str,
    pub label: &'static str,
    /// Release files are named FILE-Windows-VERSION-x64-setup.exe.
    pub file: &'static str,
    pub prefix: &'static str,
    /// The last part of the app's identity in a Store package.
    pub package: &'static str,
    pub game: bool,
}
pub const HOME: &str = "tv.cove.launcher";
pub const PLAYER: &str = "tv.cove.player";
pub const APPS: [App; 4] = [
    App { id: HOME, label: "Cove", file: "Cove", prefix: "windows-home-v", package: "CoveTV", game: false },
    App { id: PLAYER, label: "Cove Player", file: "CovePlayer", prefix: "windows-player-v", package: "CovePlayer", game: false },
    App { id: "io.github.mimmick.boostline", label: "Boostline", file: "Boostline", prefix: "windows-game-v", package: "Boostline", game: true },
    App { id: "io.github.mimmick.driftline", label: "Driftline", file: "Driftline", prefix: "windows-driftline-v", package: "Driftline", game: true },
];
pub fn app(id: &str) -> Option<&'static App> {
    APPS.iter().find(|a| a.id == id)
}

#[derive(Clone, Debug, PartialEq)]
pub struct Release {
    pub version: String,
    pub beta: bool,
    pub url: String,
    pub size: u64,
    pub sha256: String,
}
pub const REPOSITORY: &str = "mimmick/Cove";
/// No installer is anywhere near this size.
const LARGEST: u64 = 300 << 20;

pub fn version(text: &str) -> Option<[u32; 3]> {
    let mut parts = text.split('.');
    let mut out = [0; 3];
    for slot in &mut out {
        let part = parts.next()?;
        if part.is_empty() || part.len() > 9 || !part.bytes().all(|b| b.is_ascii_digit()) {
            return None;
        }
        *slot = part.parse().ok()?;
    }
    parts.next().is_none().then_some(out)
}
pub fn newer(a: &str, b: &str) -> bool {
    matches!((version(a), version(b)), (Some(a), Some(b)) if a > b)
}

pub fn newest(list: &Value, app: &App, beta: bool) -> Option<Release> {
    let mut best: Option<Release> = None;
    for r in list.as_array()? {
        // Anything unclear counts as a draft or a beta.
        let pre = r["prerelease"].as_bool().unwrap_or(true);
        if r["draft"].as_bool().unwrap_or(true) || pre && !beta {
            continue;
        }
        let Some(tag) = r["tag_name"].as_str() else { continue };
        if tag.is_empty() || matches!(tag, "." | "..") || !tag.bytes().all(|b| b.is_ascii_alphanumeric() || b"-._".contains(&b)) {
            continue;
        }
        let prefix = format!("{}-Windows-", app.file);
        for f in r["assets"].as_array().into_iter().flatten() {
            let Some(name) = f["name"].as_str() else { continue };
            let Some(v) = name.strip_prefix(&prefix).and_then(|s| s.strip_suffix("-x64-setup.exe")) else { continue };
            if version(v).is_none() || best.as_ref().is_some_and(|b| !newer(v, &b.version)) {
                continue;
            }
            // Withdrawn during security review, including mirrors under other tags.
            if !app.game && version(v) == Some([0, 1, 14]) { continue; }
            let url = format!("https://github.com/{REPOSITORY}/releases/download/{tag}/{name}");
            let size = f["size"].as_u64().unwrap_or(0);
            let hash = f["digest"].as_str().and_then(|d| d.strip_prefix("sha256:")).unwrap_or("");
            if ["b30dcd4e7838fe0ba06b59e0790767b28fd9822bb3e7fbd9407e2d8d864e4115",
                "504bea2757787634a1638b36f20bed799281bb6466fcc23a9a13c673e1a850c2"]
                .iter().any(|blocked| hash.eq_ignore_ascii_case(blocked)) { continue; }
            if f["state"] == "uploaded"
                && f["browser_download_url"].as_str().is_some_and(|u| u.eq_ignore_ascii_case(&url))
                && (1..=LARGEST).contains(&size)
                && hash.len() == 64
                && hash.bytes().all(|b| b.is_ascii_hexdigit())
            {
                best = Some(Release { version: v.into(), beta: pre, url: url.clone(), size, sha256: hash.to_ascii_lowercase() });
            }
        }
    }
    best
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    fn entry(tag: &str, file: &str, pre: bool) -> Value {
        json!({"tag_name": tag, "draft": false, "prerelease": pre, "assets": [{"name": file, "state": "uploaded", "size": 5,
            "digest": format!("sha256:{}", "A".repeat(64)), "browser_download_url": format!("https://github.com/mimmick/Cove/releases/download/{tag}/{file}")}]})
    }
    #[test]
    fn withdrawn_windows_packages_are_never_offered() {
        for app in &APPS {
            let old = entry("test", &format!("{}-Windows-0.1.14-x64-setup.exe", app.file), false);
            assert_eq!(newest(&json!([old]), app, true).is_some(), app.game);
            let mut new = entry("test", &format!("{}-Windows-0.1.15-x64-setup.exe", app.file), false);
            assert!(newest(&json!([new]), app, false).is_some());
            new["assets"][0]["digest"] = json!("sha256:B30DCD4E7838FE0BA06B59E0790767B28FD9822BB3E7FBD9407E2D8D864E4115");
            assert!(newest(&json!([new]), app, false).is_none());
        }
    }
    #[test]
    fn picks_the_newest_of_its_own() {
        let list = json!([
            entry("windows-home-v0.10.0", "Cove-Windows-0.10.0-x64-setup.exe", true),
            entry("windows-home-v0.9.0", "Cove-Windows-0.9.0-x64-setup.exe", false),
            entry("home-v9.9.9", "Cove-9.9.9.apk", false),
            entry("windows-player-v3.0.0", "CovePlayer-Windows-3.0.0-x64-setup.exe", false),
            entry("windows-home-v2.0.0", "Cove-2.0.0.apk", false),
        ]);
        assert_eq!(newest(&list, &APPS[0], true).unwrap().version, "0.10.0");
        assert_eq!(newest(&list, &APPS[0], false).unwrap().version, "0.9.0");
        assert_eq!(newest(&list, &APPS[1], false).unwrap().version, "3.0.0");
        assert!(newest(&list, &APPS[2], true).is_none());
    }
    #[test]
    fn refuses_other_hosts_and_drafts() {
        let mut bad = entry("windows-home-v1.0.0", "Cove-Windows-1.0.0-x64-setup.exe", false);
        bad["assets"][0]["browser_download_url"] = "https://example.com/x.exe".into();
        assert!(newest(&json!([bad]), &APPS[0], true).is_none());
        let mut draft = entry("windows-home-v1.0.0", "Cove-Windows-1.0.0-x64-setup.exe", false);
        draft["draft"] = true.into();
        assert!(newest(&json!([draft]), &APPS[0], true).is_none());
    }
    /// The rule the TV apps use: Release.java and PlayerRelease.java compare the start of the tag.
    #[test]
    fn tv_apps_cannot_match_a_windows_tag() {
        for app in &APPS {
            for tv in ["home-v", "player-v", "game-v", "driftline-v", "v"] {
                assert!(!app.prefix.starts_with(tv));
            }
        }
    }
    #[test]
    fn versions() {
        assert!(newer("0.10.0", "0.9.9") && !newer("1.0.0", "1.0.0") && !newer("x", "1.0.0"));
        assert!(version("1.2").is_none() && version("1.2.3.4").is_none() && version("1.+2.3").is_none());
    }
    #[test]
    fn combined_game_releases() {
        let mut game = entry("game-v1.26.0", "Boostline-Windows-0.3.2-x64-setup.exe", false);
        game["assets"].as_array_mut().unwrap().push(json!({"name":"Boostline-1.26.0-arm64-v8a.apk"}));
        let old = entry("windows-game-v0.2.0", "Boostline-Windows-0.2.0-x64-setup.exe", false);
        assert_eq!(newest(&json!([old]), &APPS[2], false).unwrap().version, "0.2.0");
        let list = json!([old, game, entry("driftline-v2.10.0","Driftline-Windows-0.3.2-x64-setup.exe",false),
            entry("game-v9.0.0","Boostline-9.0.0.apk",false),entry("other","CovePlayer-Windows-4.0.0-x64-setup.exe",false)]);
        for a in &APPS[2..] { assert_eq!(newest(&list,a,false).unwrap().version, "0.3.2"); }
        assert!(newest(&list,&APPS[0],true).is_none());
    }
}
