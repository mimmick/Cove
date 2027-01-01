//! Updates for the version from GitHub. The Store package never uses this.
use super::{data, net};
use crate::release::{newest, App, Release, REPOSITORY};
use serde_json::Value;
use sha2::{Digest, Sha256};
use std::io::{Read, Write};
use std::path::PathBuf;
use std::os::windows::fs::OpenOptionsExt;

/// Keep the verified file read-only until CreateProcess has opened it.
pub struct Installer {
    path: PathBuf,
    _lock: std::fs::File,
}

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
pub fn download(owner: &str, app: &App, r: &Release, progress: impl Fn(u32)) -> Result<Installer, String> {
    let from = net::stream(&r.url, |h| matches!(h, "github.com" | "release-assets.githubusercontent.com" | "objects.githubusercontent.com"))?;
    receive(owner, app, r, progress, from)
}
fn receive(owner: &str, app: &App, r: &Release, progress: impl Fn(u32), mut from: impl Read) -> Result<Installer, String> {
    let dir = data(owner).join("Updates");
    std::fs::create_dir_all(&dir).map_err(|e| e.to_string())?;
    let file = dir.join(format!("{}-Windows-{}-x64-setup.exe", app.file, r.version));
    let part = file.with_extension("part");

    let result = (|| {
        let mut out = std::fs::OpenOptions::new().write(true).create_new(true).share_mode(0).open(&part).map_err(|e| e.to_string())?;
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
    // Check the final file under a read-only sharing lock, on the worker thread.
    let mut lock = std::fs::OpenOptions::new().read(true).share_mode(1).open(&file)
        .map_err(|_| "Installer unavailable. Check Windows Security protection history.".to_string())?;
    let mut hash = Sha256::new();
    let mut block = [0u8; 16384];
    loop {
        let n = lock.read(&mut block).map_err(|e| e.to_string())?;
        if n == 0 { break; }
        hash.update(&block[..n]);
    }
    if format!("{:x}", hash.finalize()) != r.sha256 {
        return Err("The installer changed after download. Installation stopped.".into());
    }
    Ok(Installer { path: file, _lock: lock })
}
/// Starts a checked installer. Cove's own two close the running app and open it again. A game's shows its own steps.
pub fn install(file: &Installer, app: &App, version: &str) -> bool {
    let steps = app.game;
    let marker = data(if app.id == crate::release::HOME { "Home" } else { "Player" }).join("pending-version");
    if !steps && super::prefs::write(&marker, version.as_bytes()).is_err() { return false; }
    let quiet: &[&str] = if steps { &[] } else { &["/S", "/RELAUNCH"] };
    if std::process::Command::new(&file.path).args(quiet).spawn().is_err() {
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
    assert!(std::fs::OpenOptions::new().write(true).open(&file.path).is_err());
    assert!(std::fs::remove_file(&file.path).is_err());
    assert!(install(&file, app, &release.version));
}

/// Runs on the download worker after confirmation in Cove. NSIS can return
/// without updating a locked game, so check the actual installation as well.
pub fn install_game(path: &Installer, app: &App, version: &str) -> Result<(),String> {
    if !app.game || crate::STORE { return Err("Not a GitHub game install.".into()); }
    let status = std::process::Command::new(&path.path).arg("/S").status()
        .map_err(|e| format!("Windows could not open the {} installer. {e}",app.label))?;
    if !status.success() || super::home::version(app).as_deref() != Some(version) {
        return Err(format!("{} {} was not installed. Close the game and retry.",app.label,version));
    }
    Ok(())
}

#[cfg(test)]
#[test]
#[ignore = "downloads pinned public releases on a disposable Windows runner"]
fn live_games() {
    assert_eq!(std::env::var("GITHUB_ACTIONS").as_deref(),Ok("true"));
    let feed = list().unwrap();
    for app in crate::release::APPS.iter().filter(|a| a.game) {
        assert!(super::installed(app).is_none());
        let hashes = match app.file {
            "Boostline" => ["b0bbed194ad5e6a84d716bf52ac254c5f1f66888391bcb0ae59216f64c6cec28","656f97e7609f93bb8d085d1a76f49f78aa58b6023f98c3068525e1b903cfd5e7"],
            "Driftline" => ["3db06007fb84eb54a106db29cb9e7c76e55ad4038d7bb167843ada40d86b6be6","944b4614d437b4003f9ea901a31bd877ba79c6b5954c0092b22a84f654db10d5"],
            _ => continue,
        };
        for (i,hash) in hashes.iter().enumerate() {
            let mut releases = feed.clone();
            for row in releases.as_array_mut().unwrap() {
                if let Some(files) = row["assets"].as_array_mut() {
                    files.retain(|f| hashes[..=i].iter().any(|h| f["digest"]==format!("sha256:{h}")));
                }
            }
            let r = newest(&releases,app,false).unwrap();
            assert_eq!(r.sha256,*hash);
            if i==1 {
                assert!(crate::release::newer(&r.version,&super::home::version(app).unwrap()));
            }
            let file=download("Home",app,&r,|_|{}).unwrap();
            install_game(&file,app,&r.version).unwrap();
            println!("{} {} downloaded, verified and installed",app.label,r.version);
        }
    }
}
