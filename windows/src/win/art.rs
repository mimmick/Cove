//! Local images are available before the optional network pass. No remote
//! URL or credential is exposed to the catalog or to a browser page.
use super::{apps::banner, home::{cache, fetch, named, trim, young}, net, prefs};
use crate::steam;
use serde_json::{json, Value};
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::Duration;
use windows::core::HSTRING;
use windows::Security::Credentials::{PasswordCredential, PasswordVault};

static ACTIVE: AtomicBool = AtomicBool::new(false);
const LIMIT: usize = 5 << 20;
fn file(id: &str, source: &str) -> std::path::PathBuf {
    let folder = cache().join("tiles");
    let _ = std::fs::create_dir_all(&folder);
    folder.join(format!("{source}-{}",named(id)))
}
fn picture(bytes: &[u8]) -> Option<Value> {
    let (icon,edge) = banner(bytes)?;
    Some(json!({"icon":icon,"edge":edge,"wide":true,"source":"online"}))
}
fn save(id: &str, source: &str, bytes: &[u8]) -> Option<Value> {
    let tile = picture(bytes)?;
    let path = file(id,source);
    prefs::write(&path,&serde_json::to_vec(&tile).ok()?).ok()?;
    trim(path.parent()?,64 << 20);
    Some(tile)
}
pub fn apply(tile: &mut Value, art: Value) {
    if let (Some(t),Some(a)) = (tile.as_object_mut(),art.as_object()) { t.extend(a.clone()); }
}
pub fn cached(tile: &mut Value) {
    let Some(id) = tile["id"].as_str() else {return};
    let read = |kind| young(&file(id,kind),30).and_then(|b| serde_json::from_slice::<Value>(&b).ok());
    let art = read("chosen").or_else(|| if tile["wide"] != true && id.starts_with("steam:") { read("steam") } else { None });
    if let Some(a) = art { apply(tile,a); }
}
pub fn reset(id: &str) { let _ = std::fs::remove_file(file(id,"chosen")); }

pub fn background(ids: Vec<u32>, settings: std::sync::Arc<prefs::Prefs>, show: impl Fn(String,Value)+Send+'static) {
    if ids.is_empty() || !settings.flag("tiles.steam",false) || ACTIVE.swap(true,Ordering::AcqRel) { return; }
    std::thread::spawn(move || {
        for id in ids {
            let key = format!("steam:{id}");
            let miss = file(&key,"missing");
            let retry = file(&key,"retry");
            if young(&miss,3).is_some() || retry.metadata().and_then(|m| m.modified()).ok().and_then(|t| t.elapsed().ok()).is_some_and(|t| t.as_secs()<900) {continue}
            std::thread::sleep(Duration::from_millis(1600));
            if !settings.flag("tiles.steam",false) {break}
            let _ = prefs::write(&retry,b"wait");
            let Ok(r) = net::request(&steam::details(id),&[],1<<20) else {break};
            if r.status==429 || r.status>=500 {break}
            if r.status!=200 {continue}
            let Ok(body) = serde_json::from_slice::<Value>(&r.body) else {continue};
            match steam::header(&body,id) {
                Ok(Some(url)) if settings.flag("tiles.steam",false) => {
                    if let Ok(bytes) = fetch(url,LIMIT,|h| matches!(h,"shared.akamai.steamstatic.com"|"shared.fastly.steamstatic.com"|"shared.cloudflare.steamstatic.com"|"cdn.akamai.steamstatic.com"|"cdn.cloudflare.steamstatic.com"|"cdn.fastly.steamstatic.com")) {
                        if let Some(a)=save(&key,"steam",&bytes) { show(key,a); }
                    }
                }
                Ok(None) => { let _ = prefs::write(&miss,b"missing"); }
                _ => {}
            }
        }
        ACTIVE.store(false,Ordering::Release);
    });
}

pub fn key(change: Option<&str>) -> windows::core::Result<String> {
    let vault = PasswordVault::new()?;
    let resource = HSTRING::from("Cove.Windows.SteamGridDB");
    let user = HSTRING::from("api");
    if let Some(value) = change {
        if value.is_empty() {
            if let Ok(old) = vault.Retrieve(&resource,&user) { vault.Remove(&old)?; }
        } else {
            vault.Add(&PasswordCredential::CreatePasswordCredential(&resource,&user,&HSTRING::from(value))?)?;
        }
        return Ok(String::new());
    }
    let saved = vault.Retrieve(&resource,&user)?;
    saved.RetrievePassword()?;
    Ok(saved.Password()?.to_string())
}
pub fn choose(id: &str, name: &str, key: &str, index: usize) -> Option<Value> {
    let api = |path: &str| -> Option<Value> {
        let r = net::request(&format!("https://www.steamgriddb.com/api/v2/{path}"), &[("Authorization",&format!("Bearer {key}"))],1<<20).ok()?;
        if r.status!=200 {return None}
        serde_json::from_slice(&r.body).ok()
    };
    let target = if let Some(n)=id.strip_prefix("steam:").and_then(|v| v.parse::<u32>().ok()) {
        format!("steam/{n}")
    } else {
        let term: String = url::form_urlencoded::byte_serialize(name.as_bytes()).collect::<String>().replace('+',"%20");
        let results = api(&format!("search/autocomplete/{term}"))?;
        format!("game/{}",steam::exact_game(&results,name)?)
    };
    let grids = api(&format!("grids/{target}?dimensions=460x215,920x430&nsfw=false&humor=false&types=static"))?;
    let url = grids["data"].as_array()?.iter().filter(|g| g["nsfw"]!=true && g["humor"]!=true).nth(index)?["url"].as_str()?;
    let bytes = fetch(url,LIMIT,|h| matches!(h,"cdn2.steamgriddb.com"|"cdn.steamgriddb.com")).ok()?;
    save(id,"chosen",&bytes)
}
