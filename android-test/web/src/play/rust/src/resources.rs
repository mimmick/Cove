//! Names for the page helpers in shield.js, and harmless stand-ins for blocked files.
//! Both are Cove's own. None of them come from uBlock Origin, whose versions are GPL.
use adblock::resources::{MimeType, PermissionMask, Resource, ResourceType};
use base64::{engine::general_purpose::STANDARD, Engine as _};

/// Only lists that earned it may use helpers that change what a site stores or receives.
pub const TRUSTED: PermissionMask = PermissionMask::from_bits(1);

// The first name of each row is the one shield.js uses.
const HELPERS: &[(&[&str], bool)] = &[
    (&["set_constant", "set-constant", "set", "trusted-set-constant", "trusted-set"], false),
    (&["abort_on_property_read", "abort-on-property-read", "aopr"], false),
    (&["abort_on_property_write", "abort-on-property-write", "aopw"], false),
    (&["abort_current_script", "abort-current-script", "acs", "abort-current-inline-script", "acis"], false),
    (&["abort_on_stack_trace", "abort-on-stack-trace", "aost"], false),
    (&["prevent_window_open", "no-window-open-if", "nowoif", "prevent-window-open", "window.open-defuser"], false),
    (&["prevent_timeout", "no-setTimeout-if", "nostif", "prevent-setTimeout", "setTimeout-defuser"], false),
    (&["prevent_interval", "no-setInterval-if", "nosiif", "prevent-setInterval", "setInterval-defuser"], false),
    (&["prevent_frame", "no-requestAnimationFrame-if", "norafif", "prevent-requestAnimationFrame"], false),
    (&["prevent_listener", "addEventListener-defuser", "aeld", "prevent-addEventListener"], false),
    (&["prevent_fetch", "no-fetch-if", "prevent-fetch", "trusted-prevent-fetch"], false),
    (&["prevent_xhr", "no-xhr-if", "prevent-xhr", "trusted-prevent-xhr"], false),
    (&["faster_interval", "nano-setInterval-booster", "nano-sib", "adjust-setInterval"], false),
    (&["faster_timeout", "nano-setTimeout-booster", "nano-stb", "adjust-setTimeout"], false),
    (&["no_eval_if", "noeval-if", "prevent-eval-if"], false),
    (&["no_eval", "noeval", "noeval-silent", "silent-noeval"], false),
    (&["no_webrtc", "nowebrtc"], false),
    (&["json_prune", "json-prune"], false),
    (&["json_prune_fetch", "json-prune-fetch-response"], false),
    (&["json_prune_xhr", "json-prune-xhr-response"], false),
    (&["remove_node_text", "remove-node-text", "rmnt"], false),
    (&["remove_attr", "remove-attr", "ra"], false),
    (&["remove_class", "remove-class", "rc"], false),
    (&["set_attr", "set-attr"], false),
    (&["set_local", "set-local-storage-item"], false),
    (&["set_session", "set-session-storage-item"], false),
    (&["set_cookie", "set-cookie"], false),
    (&["remove_cookie", "remove-cookie", "cookie-remover"], false),
    (&["popads_dummy", "popads-dummy", "popads.net"], false),
    (&["replace_node_text", "replace-node-text", "rpnt", "trusted-replace-node-text", "trusted-rpnt"], true),
    (&["replace_fetch", "trusted-replace-fetch-response", "trusted-rpfr"], true),
    (&["replace_xhr", "trusted-replace-xhr-response"], true),
];

const NOOP: &str = "(function(){})();";

fn file(names: &[&str], kind: MimeType, content: &[u8]) -> Resource {
    Resource {
        name: names[0].into(),
        aliases: names[1..].iter().map(|n| n.to_string()).collect(),
        kind: ResourceType::Mime(kind),
        content: STANDARD.encode(content),
        dependencies: vec![],
        permission: PermissionMask::default(),
    }
}

pub fn all() -> Vec<Resource> {
    let mut out: Vec<Resource> = HELPERS
        .iter()
        .map(|(names, trusted)| Resource {
            name: format!("{}.js", names[0]),
            aliases: names[1..].iter().map(|n| if n.ends_with(".js") { n.to_string() } else { format!("{n}.js") }).collect(),
            kind: ResourceType::Mime(MimeType::ApplicationJavascript),
            // The engine turns this into a call by name. calls() reads the call and shield.js runs it.
            content: STANDARD.encode(format!("function {}(){{}}", names[0])),
            dependencies: vec![],
            permission: if *trusted { TRUSTED } else { PermissionMask::default() },
        })
        .collect();
    use MimeType::*;
    out.extend([
        file(&["noop.js", "noopjs", "blank-js"], ApplicationJavascript, NOOP.as_bytes()),
        file(&["noop.txt", "nooptext", "blank-text"], TextPlain, b""),
        file(&["noop.css", "noopcss", "blank-css"], TextCss, b""),
        file(&["noop.json", "noopjson"], ApplicationJson, b"{}"),
        file(&["noop.html", "noopframe", "blank-html"], TextHtml, b"<!DOCTYPE html><title></title>"),
        file(&["noop-vast2.xml", "noopvast-2.0"], TextXml, b"<VAST version=\"2.0\"></VAST>"),
        file(&["noop-vast3.xml", "noopvast-3.0"], TextXml, b"<VAST version=\"3.0\"></VAST>"),
        file(&["noop-vast4.xml", "noopvast-4.0"], TextXml, b"<VAST version=\"4.0\"></VAST>"),
        file(&["noop-vmap1.xml", "noop-vmap1.0.xml", "noopvmap-1.0"], TextXml, b"<vmap:VMAP xmlns:vmap=\"http://www.iab.net/videosuite/vmap\" version=\"1.0\"></vmap:VMAP>"),
        file(&["1x1.gif", "1x1-transparent.gif"], ImageGif, include_bytes!("stand-ins/1x1.gif")),
        file(&["2x2.png", "2x2-transparent.png"], ImagePng, include_bytes!("stand-ins/2x2.png")),
        file(&["3x2.png", "3x2-transparent.png"], ImagePng, include_bytes!("stand-ins/3x2.png")),
        file(&["32x32.png", "32x32-transparent.png"], ImagePng, include_bytes!("stand-ins/32x32.png")),
        file(&["noop-0.1s.mp3", "noopmp3-0.1s"], AudioMp3, include_bytes!("stand-ins/short.mp3")),
        file(&["noop-1s.mp4", "noopmp4-1s"], VideoMp4, include_bytes!("stand-ins/short.mp4")),
        file(&["google-ima.js", "google-ima3", "google-ima3.js"], ApplicationJavascript, include_bytes!("stand-ins/ima.js")),
        file(&["googletagservices_gpt.js", "googletagservices.com/gpt.js", "googletagservices-gpt"], ApplicationJavascript, include_bytes!("stand-ins/gpt.js")),
        file(&["googlesyndication_adsbygoogle.js", "googlesyndication.com/adsbygoogle.js", "googlesyndication-adsbygoogle"], ApplicationJavascript, include_bytes!("stand-ins/adsbygoogle.js")),
        file(&["google-analytics_analytics.js", "google-analytics.com/analytics.js", "google-analytics"], ApplicationJavascript, include_bytes!("stand-ins/analytics.js")),
        file(&["googletagmanager_gtm.js", "googletagmanager.com/gtm.js", "googletagmanager-gtm"], ApplicationJavascript, include_bytes!("stand-ins/gtm.js")),
        file(&["amazon_apstag.js", "amazon-adsystem.com/aax2/apstag.js", "amazon-apstag"], ApplicationJavascript, include_bytes!("stand-ins/apstag.js")),
        file(&["prebid-ads.js", "prebid-ads"], ApplicationJavascript, b"window.canRunAds=true;window.isAdBlockActive=false;"),
    ]);
    out
}

/// The helper calls in a script the engine wrote, as `[[name,[arguments]],...]`.
pub fn calls(script: &str) -> Vec<serde_json::Value> {
    let mut out = Vec::new();
    let mut lines = script.lines();
    while let Some(line) = lines.next() {
        if line != "try {" {
            continue;
        }
        let Some(call) = lines.next() else { break };
        let Some((name, rest)) = call.split_once('(') else { continue };
        let Some(inside) = rest.strip_suffix(')') else { continue };
        if let Ok(arguments) = serde_json::from_str::<serde_json::Value>(&format!("[{inside}]")) {
            out.push(serde_json::json!([name, arguments]));
        }
    }
    out
}
