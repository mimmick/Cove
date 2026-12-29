//! Narrow native bridge for the owner's Cove sync Worker. No credentials go to WebView2.
use super::net;
use serde_json::{json, Value};
use windows::core::HSTRING;
use windows::Security::Credentials::{PasswordCredential, PasswordVault};

const MAX: usize = 3_000_000;
pub fn valid(op: &str, host: &str, body: &str) -> bool {
    matches!(op, "claim" | "sync") && !host.is_empty() && host.len() <= 63 &&
        host.bytes().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == b'-') &&
        body.len() <= MAX
}
fn vault(change: Option<&str>) -> windows::core::Result<String> {
    let vault = PasswordVault::new()?;
    let resource = HSTRING::from("Cove.Windows.ProfileCloud");
    let user = HSTRING::from("session");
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
pub fn forget() -> bool { vault(Some("")).is_ok() }
pub fn session(host: &str) -> Option<String> {
    let data: Value = serde_json::from_str(&vault(None).ok()?).ok()?;
    if data["host"] != host { return None; }
    data["ticket"].as_str().map(str::to_owned)
}
pub fn claim(host: &str, expected: &str, result: Value) -> Value {
    if result.get("error").is_some() { return result; }
    let (Some(owner), Some(ticket)) = (result["owner"].as_str(), result["ticket"].as_str()) else {
        return error("Invalid pairing response.");
    };
    if owner.len() != 43 || !owner.bytes().all(|c| c.is_ascii_alphanumeric() || b"-_".contains(&c)) ||
        !expected.is_empty() && owner != expected || ticket.len() > 2048 ||
        !ticket.contains('.') || !ticket.bytes().all(|c| c.is_ascii_alphanumeric() || b"-_.".contains(&c)) {
        return error("This device is associated with another Google account.");
    }
    if vault(Some(&json!({"host":host,"ticket":ticket}).to_string())).is_err() {
        return error("Windows could not protect the sync credentials.");
    }
    json!({"host":host,"owner":owner})
}
pub fn error(message: &str) -> Value { json!({"error":message}) }
pub fn request(op: &str, host: &str, body: &str, session: Option<&str>) -> Value {
    if !valid(op,host,body) { return error("Invalid sync request."); }
    let url = format!("https://cove-sync.{host}.workers.dev/{op}");
    let response = net::post_json(&url, body, session, MAX);
    match response {
        Ok(r) => {
            let value = serde_json::from_slice::<Value>(&r.body).unwrap_or(Value::Null);
            if r.status == 200 {
                if op == "claim" { value } else if value["save"].is_object() { json!({"save": value["save"]}) } else { error("Invalid sync response.") }
            } else if r.status == 401 { error("Reconnect Google Drive.") }
            else { error(value["error"].as_str().filter(|s| s.len() < 200).unwrap_or("Sync unavailable. Local saves are safe.")) }
        }
        Err(_) => error("Sync unavailable. Local saves are safe."),
    }
}
