//! Narrow native bridge for the owner's Cove sync Worker. No credentials go to WebView2.
use super::net;
use serde_json::{json, Value};
use windows::core::HSTRING;
use windows::Security::Credentials::{PasswordCredential, PasswordVault};

pub const SYNC_HOST: &str = "the-lineup";
pub const SYNC_URL: &str = "https://cove-sync.the-lineup.workers.dev";
const MAX: usize = 3_000_000;
pub fn valid(op: &str, host: &str, body: &str) -> bool {
    matches!(op, "claim" | "sync") && host == SYNC_HOST &&
        body.len() <= MAX
}
pub fn valid_slot(slot: &str) -> bool {
    slot == "main" || slot.len() == 32 && slot.bytes().all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(&c))
}
fn vault(slot: &str, change: Option<&str>) -> windows::core::Result<String> {
    let vault = PasswordVault::new()?;
    let resource = HSTRING::from("Cove.Windows.ProfileCloud");
    let user = HSTRING::from(if slot == "main" { "session" } else { slot });
    if let Some(value) = change {
        if value.is_empty() {
            if let Ok(old) = vault.Retrieve(&resource, &user) { vault.Remove(&old)?; }
        } else {
            vault.Add(&PasswordCredential::CreatePasswordCredential(&resource, &user, &HSTRING::from(value))?)?;
        }
        return Ok(String::new());
    }
    let item = vault.Retrieve(&resource, &user)?;
    item.RetrievePassword()?;
    Ok(item.Password()?.to_string())
}
pub fn forget(slot: &str) -> bool { valid_slot(slot) && vault(slot, Some("")).is_ok() }
pub fn session(slot: &str, host: &str) -> Option<String> {
    let data: Value = serde_json::from_str(&vault(slot, None).ok()?).ok()?;
    if data["host"] != host { return None; }
    data["ticket"].as_str().map(str::to_owned)
}
pub fn claim(slot: &str, host: &str, expected: &str, result: Value) -> Value {
    if result.get("error").is_some() { return result; }
    let (Some(owner), Some(ticket)) = (result["owner"].as_str(), result["ticket"].as_str()) else {
        return error("Invalid pairing response.");
    };
    if owner.len() != 43 || !owner.bytes().all(|c| c.is_ascii_alphanumeric() || b"-_".contains(&c)) ||
        !expected.is_empty() && owner != expected || ticket.len() > 2048 ||
        !ticket.contains('.') || !ticket.bytes().all(|c| c.is_ascii_alphanumeric() || b"-_.".contains(&c)) {
        return error("This profile is associated with another Google account.");
    }
    if vault(slot, Some(&json!({"host":host,"ticket":ticket}).to_string())).is_err() {
        return error("Windows could not protect the sync credentials.");
    }
    json!({"host":host,"owner":owner})
}
pub fn error(message: &str) -> Value { json!({"error":message}) }
pub fn request(op: &str, host: &str, body: &str, session: Option<&str>) -> Value {
    if !valid(op,host,body) { return error("Invalid sync request."); }
    let url = format!("{SYNC_URL}/{op}");
    let response = net::post_json(&url, body, session, MAX);
    match response {
        Ok(r) => {
            let value = serde_json::from_slice::<Value>(&r.body).unwrap_or(Value::Null);
            if r.status == 200 {
                if op == "claim" { value } else if value["save"].is_object() || value["unchanged"] == true { json!({"save": value["save"], "revision": value["revision"], "delta": value["delta"], "unchanged": value["unchanged"]}) } else { error("Invalid sync response.") }
            } else if r.status == 401 { error("Reconnect Google Drive.") }
            else { error(value["error"].as_str().filter(|s| s.len() < 200).unwrap_or("Sync unavailable. Local saves are safe.")) }
        }
        Err(_) => error("Sync unavailable. Local saves are safe."),
    }
}
