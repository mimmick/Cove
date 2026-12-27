//! Cove Player's ad blocking for the Google Play version, built on Brave's adblock-rust (MPL 2.0).
pub mod lists;
pub mod resources;

use adblock::{lists::{FilterSet, ParseOptions}, request::Request, Engine};
use jni::{objects::{JByteArray, JClass, JObjectArray, JString}, sys::{jboolean, jbyteArray, jstring}, JNIEnv};
use serde_json::{json, Value};
use std::{collections::HashSet, sync::RwLock};

static ENGINE: RwLock<Option<Engine>> = RwLock::new(None);

pub fn build(sources: Vec<(String, bool)>) -> Engine {
    let mut set = FilterSet::new(false);
    for (text, trusted) in sources {
        let permissions = if trusted { resources::TRUSTED } else { Default::default() };
        set.add_filter_list(lists::applicable(&text), ParseOptions { permissions, ..Default::default() });
    }
    let mut engine = Engine::new_with_filter_set(set);
    engine.use_resources(resources::all());
    engine
}

pub fn load(data: &[u8]) -> Option<Engine> {
    let mut engine = Engine::default();
    engine.deserialize(data).ok()?;
    engine.use_resources(resources::all());
    Some(engine)
}

/// None lets a request through. An empty string blocks it. Anything else is a stand-in, as a data address.
/// WebView does not say what a request is for, so `kind` can name several possibilities.
pub fn check(engine: &Engine, url: &str, source: &str, kind: &str) -> Option<String> {
    let mut hit = None;
    for kind in kind.split(',') {
        let Ok(request) = Request::new(url, source, kind, "get") else { continue };
        let result = engine.check_network_request(&request);
        // An exception for any of the possibilities counts, so that a guess never breaks a page.
        if result.exception.is_some() && !result.important {
            return None;
        }
        if result.should_block() && hit.is_none() {
            hit = Some(result.redirect.unwrap_or_default());
        }
    }
    hit
}

fn hide<'a>(selectors: impl IntoIterator<Item = &'a String>) -> String {
    let mut css = String::new();
    for selector in selectors {
        // One rule each: a selector this browser cannot read then only costs its own rule.
        if !selector.contains(['{', '}']) {
            css.push_str(selector);
            css.push_str("{display:none!important}\n");
        }
    }
    css
}

/// Everything a page needs before it starts: styles, helper calls and rules that need a script.
pub fn page(engine: &Engine, url: &str) -> String {
    let found = engine.url_cosmetic_resources(url);
    let mut css = hide(&found.hide_selectors);
    let mut rules: Vec<Value> = Vec::new();
    for text in &found.procedural_actions {
        let Ok(rule) = serde_json::from_str::<Value>(text) else { continue };
        let steps = rule["selector"].as_array().map_or(0, Vec::len);
        let (first, style) = (&rule["selector"][0], &rule["action"]);
        match (steps, first["type"].as_str(), first["arg"].as_str(), style["type"].as_str(), style["arg"].as_str()) {
            (1, Some("css-selector"), Some(selector), Some("style"), Some(style)) if !selector.contains(['{', '}']) && !style.contains(['{', '}']) => {
                css.push_str(&format!("{selector}{{{style}}}\n"))
            }
            _ => rules.push(rule),
        }
    }
    json!({"css": css, "rules": rules, "run": resources::calls(&found.injected_script), "except": found.exceptions, "generic": !found.generichide}).to_string()
}

/// Styles for general rules that name one of these classes or ids.
pub fn named(engine: &Engine, query: &str) -> String {
    let Ok(q) = serde_json::from_str::<Value>(query) else { return String::new() };
    let words = |key: &str| -> Vec<String> {
        q[key].as_array().into_iter().flatten().filter_map(|v| v.as_str().map(str::to_owned)).collect()
    };
    let except: HashSet<String> = words("except").into_iter().collect();
    hide(&engine.hidden_class_id_selectors(words("classes"), words("ids"), &except))
}

fn text(env: &mut JNIEnv, value: &JString) -> String {
    env.get_string(value).map(Into::into).unwrap_or_default()
}
fn reply(env: &mut JNIEnv, value: Option<String>) -> jstring {
    value.and_then(|v| env.new_string(v).ok()).map_or(std::ptr::null_mut(), |v| v.into_raw())
}
fn ask<T>(f: impl FnOnce(&Engine) -> T) -> Option<T> {
    ENGINE.read().ok()?.as_ref().map(f)
}

#[no_mangle]
pub extern "system" fn Java_tv_cove_browser_Blocklist_load(env: JNIEnv, _: JClass, data: JByteArray) -> jboolean {
    let Some(engine) = env.convert_byte_array(&data).ok().and_then(|d| load(&d)) else { return 0 };
    if let Ok(mut slot) = ENGINE.write() {
        *slot = Some(engine);
    }
    1
}

/// Builds and uses a new set of rules. Returns it in the form that loads quickly next time.
#[no_mangle]
pub extern "system" fn Java_tv_cove_browser_Blocklist_build(mut env: JNIEnv, _: JClass, lists: JObjectArray, trusted: JByteArray) -> jbyteArray {
    let trust = env.convert_byte_array(&trusted).unwrap_or_default();
    let mut sources = Vec::new();
    for i in 0..env.get_array_length(&lists).unwrap_or(0) {
        let Ok(item) = env.get_object_array_element(&lists, i) else { continue };
        let bytes = env.convert_byte_array(JByteArray::from(item)).unwrap_or_default();
        sources.push((String::from_utf8_lossy(&bytes).into_owned(), trust.get(i as usize) == Some(&1)));
    }
    let engine = build(sources);
    let data = engine.serialize();
    if let Ok(mut slot) = ENGINE.write() {
        *slot = Some(engine);
    }
    env.byte_array_from_slice(&data).map_or(std::ptr::null_mut(), |a| a.into_raw())
}

#[no_mangle]
pub extern "system" fn Java_tv_cove_browser_Blocklist_check(mut env: JNIEnv, _: JClass, url: JString, source: JString, kind: JString) -> jstring {
    let (url, source, kind) = (text(&mut env, &url), text(&mut env, &source), text(&mut env, &kind));
    let answer = ask(|e| check(e, &url, &source, &kind)).flatten();
    reply(&mut env, answer)
}

#[no_mangle]
pub extern "system" fn Java_tv_cove_browser_Blocklist_page(mut env: JNIEnv, _: JClass, url: JString) -> jstring {
    let url = text(&mut env, &url);
    let answer = ask(|e| page(e, &url));
    reply(&mut env, answer)
}

#[no_mangle]
pub extern "system" fn Java_tv_cove_browser_Blocklist_named(mut env: JNIEnv, _: JClass, query: JString) -> jstring {
    let query = text(&mut env, &query);
    let answer = ask(|e| named(e, &query));
    reply(&mut env, answer)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn sample() -> Engine {
        build(vec![
            ("||ads.example^\n||cdn.example/ad.js$script\n@@||ads.example/ok.js\n###promo\nsite.example##.box > .ad\nsite.example##.item:has-text(Sponsored)\nsite.example##+js(trusted-replace-fetch-response, a, b)\n".into(), false),
            ("site.example##+js(set, foo.bar, true)\nsite.example##+js(nostif, /a\"b/, 100)\nsite.example##.gap:style(margin: 0 !important)\n||cdn.example/pixel.gif$image,redirect=1x1.gif\n".into(), true),
        ])
    }
    #[test]
    fn requests() {
        for e in [sample(), load(&sample().serialize()).unwrap()] {
            let site = "https://site.example/";
            assert_eq!(check(&e, "https://ads.example/x.js", site, "script").as_deref(), Some(""));
            assert_eq!(check(&e, "https://ads.example/ok.js", site, "script"), None);
            assert_eq!(check(&e, "https://cdn.example/ad.js", site, "image"), None);
            assert_eq!(check(&e, "https://cdn.example/ad.js", site, "xmlhttprequest,script").as_deref(), Some(""));
            assert!(check(&e, "https://cdn.example/pixel.gif", site, "image").unwrap().starts_with("data:image/gif;base64,"));
            assert_eq!(check(&e, "https://site.example/app.js", site, "script"), None);
        }
    }
    #[test]
    fn pages() {
        let e = sample();
        let p: Value = serde_json::from_str(&page(&e, "https://site.example/a")).unwrap();
        assert!(p["css"].as_str().unwrap().contains(".box > .ad{display:none!important}"), "{p}");
        assert!(p["css"].as_str().unwrap().contains(".gap{margin: 0 !important}"), "{p}");
        assert_eq!(p["rules"].as_array().unwrap().len(), 1);
        let run = p["run"].to_string();
        assert!(run.contains(r#"["set_constant",["foo.bar","true"]]"#), "{run}");
        assert!(run.contains(r#"["prevent_timeout",["/a\"b/","100"]]"#), "{run}");
        // A list without that permission cannot rewrite what a site receives.
        assert!(!run.contains("replace_fetch"), "{run}");
        assert_eq!(named(&e, r#"{"classes":["x"],"ids":["promo"],"except":[]}"#), "#promo{display:none!important}\n");
    }
}
