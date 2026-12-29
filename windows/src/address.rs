//! What the address field accepts. The same rules as Address.java.
use url::Url;

pub const LITE: &str = "https://lite.duckduckgo.com/lite/?q=";
pub const STANDARD: &str = "https://duckduckgo.com/?q=";

/// A web address without a name or password in it.
pub fn web(text: &str) -> bool {
    text.len() <= 4096
        && !text.contains(char::is_whitespace)
        && Url::parse(text).is_ok_and(|u| matches!(u.scheme(), "http" | "https") && u.host_str().is_some_and(|h| !h.is_empty()) && u.username().is_empty() && u.password().is_none())
}
pub fn host(text: &str) -> String {
    Url::parse(text).ok().and_then(|u| u.host_str().map(str::to_ascii_lowercase)).unwrap_or_default()
}
fn schemed(text: &str) -> bool {
    let Some((scheme, rest)) = text.split_once(':') else { return false };
    let named = scheme.starts_with(|c: char| c.is_ascii_alphabetic()) && scheme.chars().all(|c| c.is_ascii_alphanumeric() || "+.-".contains(c));
    let port = rest.split(['/', '?', '#']).next().unwrap_or("");
    let place = scheme.eq_ignore_ascii_case("localhost") || scheme.contains('.');
    named && !(place && !port.is_empty() && port.bytes().all(|b| b.is_ascii_digit()))
}
pub fn resolve(value: &str, lite: bool) -> Option<String> {
    let text = value.trim();
    if text.is_empty() || text.contains(['\\', '\n', '\r']) {
        return None;
    }
    let low = text.to_ascii_lowercase();
    if low.starts_with("http:") || low.starts_with("https:") {
        return web(text).then(|| text.to_owned());
    }
    if schemed(text) {
        return None;
    }
    if (text.contains('.') || low.starts_with("localhost") || text.starts_with('[')) && !text.contains(char::is_whitespace) {
        let url = format!("https://{text}");
        if web(&url) {
            return Some(url);
        }
        if text.contains('@') {
            return None;
        }
    }
    let query: String = url::form_urlencoded::byte_serialize(text.as_bytes()).collect();
    Some(format!("{}{query}", if lite { LITE } else { STANDARD }))
}
/// The words behind a search page, or the address itself.
pub fn editable(url: &str) -> String {
    if url.starts_with(LITE) || url.starts_with(STANDARD) {
        if let Some((_, q)) = Url::parse(url).ok().as_ref().and_then(|u| u.query_pairs().find(|(k, _)| k == "q")) {
            return q.into_owned();
        }
    }
    if web(url) { url.to_owned() } else { String::new() }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn addresses_and_searches() {
        assert_eq!(resolve("example.com/a", true).unwrap(), "https://example.com/a");
        assert_eq!(resolve("localhost:8080", true).unwrap(), "https://localhost:8080");
        assert_eq!(resolve("the office s2", true).unwrap(), "https://lite.duckduckgo.com/lite/?q=the+office+s2");
        assert_eq!(resolve("cats", false).unwrap(), "https://duckduckgo.com/?q=cats");
        for bad in ["", "javascript:alert(1)", "file:///c:/x", "https://a:b@c.com", "user@site.com:x", "a\\b"] {
            assert_eq!(resolve(bad, true), None, "{bad}");
        }
        assert_eq!(editable(&resolve("a & b", true).unwrap()), "a & b");
        assert_eq!(editable("https://x.org/"), "https://x.org/");
        assert_eq!(editable("about:blank"), "");
    }
}
