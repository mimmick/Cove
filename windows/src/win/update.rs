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
pub fn download(app: &App, r: &Release, progress: impl Fn(u32)) -> Result<PathBuf, String> {
    let dir = data("Updates");
    let file = dir.join(format!("{}-Windows-{}-x64-setup.exe", app.file, r.version));
    let part = file.with_extension("part");
    let mut from = net::stream(&r.url, |h| matches!(h, "github.com" | "release-assets.githubusercontent.com" | "objects.githubusercontent.com"))?;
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
/// Starts a checked installer. Cove's own two close the running app by themselves. A game's shows its own steps.
pub fn install(file: &std::path::Path, steps: bool) -> bool {
    let quiet: &[&str] = if steps { &[] } else { &["/SILENT", "/NORESTART", "/CLOSEAPPLICATIONS", "/RELAUNCH"] };
    std::process::Command::new(file).args(quiet).spawn().is_ok()
}
/// Removes installers from earlier updates.
pub fn tidy() {
    for f in std::fs::read_dir(data("Updates")).into_iter().flatten().flatten() {
        let _ = std::fs::remove_file(f.path());
    }
}
