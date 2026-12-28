//! Updates for the version from GitHub. The Store package never uses this.
use super::{data, net};
use crate::release::{newest, App, Release, REPOSITORY};
use serde_json::Value;
use sha2::{Digest, Sha256};
use std::io::{Read, Write};
use std::path::PathBuf;

pub fn list() -> Result<Value, String> {
    let mut all = Vec::new();
    for page in 1..=5 {
        let url = format!("https://api.github.com/repos/{REPOSITORY}/releases?per_page=100&page={page}");
        let r = net::request(&url, &[("Accept", "application/vnd.github+json")], 8 << 20)
            .map_err(|_| "Could not reach GitHub. Check your internet connection.".to_owned())?;
        match r.status {
            200 => {}
            403 | 429 => return Err("GitHub is limiting requests. Try again later.".into()),
            s => return Err(format!("GitHub answered {s}. Try again later.")),
        }
        let Ok(Value::Array(rows)) = serde_json::from_slice(&r.body) else { return Err("GitHub's answer could not be read.".into()) };
        let last = rows.len() < 100;
        all.extend(rows);
        if last {
            break;
        }
    }
    Ok(Value::Array(all))
}
pub fn find(app: &App, beta: bool) -> Result<Option<Release>, String> {
    Ok(newest(&list()?, app, beta))
}
/// Downloads an installer and checks it against the checksum that GitHub publishes for it.
pub fn download(owner: &str, app: &App, r: &Release, progress: impl Fn(u32)) -> Result<PathBuf, String> {
    let from = net::stream(&r.url, |h| matches!(h, "github.com" | "release-assets.githubusercontent.com" | "objects.githubusercontent.com"))?;
    receive(owner, app, r, progress, from)
}
fn receive(owner: &str, app: &App, r: &Release, progress: impl Fn(u32), mut from: impl Read) -> Result<PathBuf, String> {
    let dir = data(owner).join("Updates");
    std::fs::create_dir_all(&dir).map_err(|e| e.to_string())?;
    let file = dir.join(format!("{}-Windows-{}-x64-setup.exe", app.file, r.version));
    let part = file.with_extension("part");

    let result = (|| {
        let mut out = std::fs::File::create(&part).map_err(|e| e.to_string())?;
        let (mut hash, mut count, mut last, mut block) = (Sha256::new(), 0u64, u32::MAX, vec![0; 1 << 16]);
        loop {
            let n = from.read(&mut block).map_err(|_| "The download stopped early.".to_owned())?;
            if n == 0 {
                break;
            }
            count += n as u64;
            if count > r.size {
                return Err("The download was larger than expected.".to_owned());
            }
            hash.update(&block[..n]);
            out.write_all(&block[..n]).map_err(|e| e.to_string())?;
            let percent = (count * 100 / r.size) as u32;
            if percent != last {
                last = percent;
                progress(percent);
            }
        }
        let sum: String = hash.finalize().iter().map(|b| format!("{b:02x}")).collect();
        if count != r.size || sum != r.sha256 {
            return Err("The download did not match its checksum, so it was not opened.".into());
        }
        out.sync_all().map_err(|e| e.to_string())
    })();
    if let Err(e) = result {
        let _ = std::fs::remove_file(&part);
        return Err(e);
    }
    std::fs::rename(&part, &file).map_err(|e| e.to_string())?;
    Ok(file)
}
/// Starts a checked installer. Cove's own two close the running app and open it again. A game's shows its own steps.
pub fn install(file: &std::path::Path, app: &App, version: &str) -> bool {
    let steps = app.game;
    let marker = data(if app.id == crate::release::HOME { "Home" } else { "Player" }).join("pending-version");
    if !steps && super::prefs::write(&marker, version.as_bytes()).is_err() { return false; }
    let quiet: &[&str] = if steps { &[] } else { &["/S", "/RELAUNCH"] };
    if std::process::Command::new(file).args(quiet).spawn().is_err() {
        if !steps { let _ = std::fs::remove_file(marker); }
        return false;
    }
    true
}
/// Removes installers from earlier updates.
pub fn startup(owner: &str) {
    let marker = data(owner).join("pending-version");
    if let Ok(expected) = std::fs::read_to_string(&marker) {
        let _ = std::fs::remove_file(marker);
        if crate::release::newer(&expected, crate::VERSION) {
            super::tell(owner, &format!("The update to {expected} did not finish. You are still running {}. Close other copies and try again.", crate::VERSION));
        }
    }
    for f in std::fs::read_dir(data(owner).join("Updates")).into_iter().flatten().flatten() {
        let _ = std::fs::remove_file(f.path());
    }
}

// Only the Windows test executable can substitute a local installer stream.
// The release parser still validates a GitHub URL. No production host override.
#[cfg(test)]
#[test]
#[ignore = "replaces the installed app on an isolated Windows CI runner"]
fn local_installer() {
    use serde_json::json;
    let path = PathBuf::from(std::env::var_os("COVE_TEST_INSTALLER").unwrap());
    let name = path.file_name().unwrap().to_str().unwrap();
    let app = crate::release::APPS.iter().find(|a| name.starts_with(&format!("{}-Windows-", a.file))).unwrap();
    let owner = if app.id == crate::release::HOME { "Home" } else { "Player" };
    let bytes = std::fs::read(&path).unwrap();
    let tag = format!("{}{}", app.prefix, crate::VERSION);
    let feed = json!([{"tag_name":tag,"draft":false,"prerelease":true,"assets":[{
        "name":name,"state":"uploaded","size":bytes.len(),"digest":format!("sha256:{:x}",Sha256::digest(&bytes)),
        "browser_download_url":format!("https://github.com/{REPOSITORY}/releases/download/{tag}/{name}")
    }]}]);
    let release = newest(&feed, app, true).unwrap();
    assert!(crate::release::newer(&release.version, "0.1.0"));
    let mut damaged = bytes.clone();
    damaged[0] ^= 1;
    assert!(receive(owner, app, &release, |_| {}, &damaged[..]).is_err());
    let file = receive(owner, app, &release, |_| {}, &bytes[..]).unwrap();
    assert!(install(&file, app, &release.version));
}
