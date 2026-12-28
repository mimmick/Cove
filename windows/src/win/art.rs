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
    let art=std::fs::read(choice(id)).ok().and_then(|b|serde_json::from_slice(&b).ok())
        .or_else(||read("chosen")).or_else(|| {
            if tile["wide"] != true && id.starts_with("steam:") {read("steam")}
            else if needs_grid(tile) && !file(id,"local").exists(){read("grid")}
            else {None}
        });
    if let Some(a) = art { apply(tile,a); }
}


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

fn sample() -> bool {
    std::env::var_os("COVE_TEST").is_some() && std::env::var_os("COVE_TEST_ART").is_some()
}
pub fn key(change: Option<&str>) -> windows::core::Result<String> {
    if sample() {return Ok(String::new())}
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
// Keep manual choices outside the disposable download cache.
fn choice(id: &str) -> std::path::PathBuf {
    let dir=super::data("Home").join("Artwork");
    let _=std::fs::create_dir_all(&dir);
    dir.join(named(id))
}
pub fn select(id: &str, tile: &Value) -> bool {
    let Ok(bytes)=serde_json::to_vec(tile) else {return false};
    prefs::write(&choice(id),&bytes).is_ok()
}
pub fn reset(id: &str) {
    for path in [choice(id),file(id,"chosen"),file(id,"grid")] { let _=std::fs::remove_file(path); }
    let _=prefs::write(&file(id,"local"),b"local");
}

pub fn needs_grid(tile: &Value) -> bool {
    tile["storeGame"]==true && tile["get"]!=true &&
        !tile["id"].as_str().unwrap_or("").starts_with("steam:") &&
        (tile["wide"]!=true || !tile["icon"].is_string())
}
fn candidates(id: &str,name: &str,token: &str) -> Result<Vec<String>, &'static str> {
    let api = |path: &str| -> Result<Value,&'static str> {
        let r=net::request(&format!("https://www.steamgriddb.com/api/v2/{path}"),
            &[("Authorization",&format!("Bearer {token}"))],1<<20).map_err(|_|"SteamGridDB is unreachable.")?;
        match r.status {
            200 => serde_json::from_slice(&r.body).map_err(|_|"Invalid SteamGridDB response."),
            401|403 => Err("Check your SteamGridDB key in Tile artwork."),
            429 => Err("SteamGridDB is busy. Try again later."),
            404 => Ok(json!({"data":[]})),
            _ => Err("SteamGridDB could not load artwork."),
        }
    };
    let target = if let Some(n)=id.strip_prefix("steam:").and_then(|v| v.parse::<u32>().ok()) {
        format!("steam/{n}")
    } else {
        let term: String = url::form_urlencoded::byte_serialize(name.as_bytes()).collect::<String>().replace('+',"%20");
        let results = api(&format!("search/autocomplete/{term}"))?;
        let Some(game)=steam::exact_game(&results,name) else {return Ok(vec![])};
        format!("game/{game}")
    };
    let grids=api(&format!("grids/{target}?dimensions=460x215,920x430&nsfw=false&humor=false&types=static"))?;
    Ok(grids["data"].as_array().into_iter().flatten()
        .filter(|g|g["nsfw"]!=true && g["humor"]!=true)
        .filter_map(|g|g["url"].as_str().map(str::to_owned)).take(6).collect())
}
fn grid_bytes(url:&str) -> Option<Vec<u8>> {
    let bytes=fetch(url,LIMIT,|h|matches!(h,"cdn2.steamgriddb.com"|"cdn.steamgriddb.com")).ok()?;
    let (w,h)=image::ImageReader::new(std::io::Cursor::new(&bytes)).with_guessed_format().ok()?.into_dimensions().ok()?;
    matches!((w,h),(460,215)|(920,430)).then_some(bytes)
}
pub fn previews(id:&str,name:&str,token:&str) -> Result<Vec<Value>, &'static str> {
    if sample() {
        return Ok(["banner/Boostline.webp","banner/Driftline.webp"].iter()
            .filter_map(|p|super::asset(p).and_then(picture)).collect())
    }
    let urls=candidates(id,name,token)?;
    if urls.is_empty(){return Err("No exact match with wide artwork was found.")}
    let mut tiles=Vec::new();
    for url in urls {
        if let Some(tile)=grid_bytes(&url).and_then(|b|picture(&b)){ tiles.push(tile); }
    }
    if tiles.is_empty(){Err("The previews could not be downloaded.")}else{Ok(tiles)}
}

static GRID_ACTIVE:AtomicBool=AtomicBool::new(false);
pub fn fill(games:Vec<(String,String)>, settings:std::sync::Arc<prefs::Prefs>, show:impl Fn(String,Value)+Send+'static){
    if games.is_empty() || !settings.flag("tiles.grid",false) || GRID_ACTIVE.swap(true,Ordering::AcqRel){return}
    std::thread::spawn(move || {
        if let Ok(token)=key(None){
            for (id,name) in games {
                let miss=file(&id,"grid-miss");
                let retry=file(&id,"grid-retry");
                if file(&id,"local").exists() || young(&miss,3).is_some() ||
                    retry.metadata().and_then(|m|m.modified()).ok().and_then(|t|t.elapsed().ok()).is_some_and(|d|d.as_secs()<900){continue}
                std::thread::sleep(Duration::from_secs(2));
                if !settings.flag("tiles.grid",false){break}
                let _=prefs::write(&retry,b"wait");
                let Ok(urls)=candidates(&id,&name,&token) else {break};
                if urls.is_empty(){let _=prefs::write(&miss,b"missing");continue}
                if !settings.flag("tiles.grid",false){break}
                if let Some(bytes)=urls.iter().find_map(|u|grid_bytes(u)) {
                    if !file(&id,"local").exists() && !choice(&id).exists() {
                        if let Some(tile)=save(&id,"grid",&bytes){show(id,tile)}
                    }
                }
            }
        }
        GRID_ACTIVE.store(false,Ordering::Release);
    });
}
