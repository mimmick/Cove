//! Small downloads, with limits.
use std::io::Read;
use std::sync::OnceLock;
use std::time::Duration;
use ureq::tls::{RootCerts, TlsConfig, TlsProvider};
use ureq::Agent;

fn agent() -> &'static Agent {
    static AGENT: OnceLock<Agent> = OnceLock::new();
    AGENT.get_or_init(|| {
        Agent::config_builder()
            // Windows' own TLS and certificates.
            .tls_config(TlsConfig::builder().provider(TlsProvider::NativeTls).root_certs(RootCerts::PlatformVerifier).build())
            .https_only(true)
            .max_redirects(0)
            .max_redirects_will_error(false)
            .http_status_as_error(false)
            .timeout_connect(Some(Duration::from_secs(8)))
            .timeout_recv_response(Some(Duration::from_secs(15)))
            .build()
            .into()
    })
}
pub struct Reply {
    pub status: u16,
    pub headers: ureq::http::HeaderMap,
    pub body: Vec<u8>,
}
impl Reply {
    pub fn header(&self, name: &str) -> Option<&str> {
        self.headers.get(name)?.to_str().ok()
    }
}
pub fn request(url: &str, headers: &[(&str, &str)], limit: usize) -> Result<Reply, String> {
    let mut r = agent().get(url).header("User-Agent", "CoveTV/0.9");
    for (k, v) in headers {
        r = r.header(*k, *v);
    }
    let reply = r.call().map_err(|e| e.to_string())?;
    let (parts, body) = reply.into_parts();
    let mut out = Vec::new();
    body.into_reader().take(limit as u64 + 1).read_to_end(&mut out).map_err(|e| e.to_string())?;
    if out.len() > limit {
        return Err("The answer was larger than expected.".into());
    }
    Ok(Reply { status: parts.status.as_u16(), headers: parts.headers, body: out })
}
pub fn get(url: &str, limit: usize) -> Result<Vec<u8>, String> {
    let r = request(url, &[], limit)?;
    if r.status == 200 { Ok(r.body) } else { Err(format!("Status {}", r.status)) }
}
/// Follows redirects to hosts that `allowed` accepts and hands over the open stream.
pub fn stream(url: &str, allowed: impl Fn(&str) -> bool) -> Result<impl Read, String> {
    let mut url = url::Url::parse(url).map_err(|e| e.to_string())?;
    for _ in 0..5 {
        if url.scheme() != "https" || !url.username().is_empty() || url.port().is_some() || !allowed(url.host_str().unwrap_or("")) {
            return Err("Unexpected download address.".into());
        }
        let r = agent().get(url.as_str()).header("User-Agent", "CoveTV/0.9").call().map_err(|e| e.to_string())?;
        let status = r.status().as_u16();
        if (301..=308).contains(&status) {
            let to = r.headers().get("location").and_then(|l| l.to_str().ok()).ok_or("Missing download address.")?;
            url = url.join(to).map_err(|e| e.to_string())?;
            continue;
        }
        if status != 200 {
            return Err(format!("The server answered {status}. Try again later."));
        }
        return Ok(r.into_body().into_reader());
    }
    Err("Too many redirects.".into())
}

/// Bounded JSON POST, using the same HTTPS-only, no-redirect agent.
pub fn post_json(url: &str, body: &str, bearer: Option<&str>, limit: usize) -> Result<Reply, String> {
    let mut r = agent().post(url).header("Content-Type", "application/json");
    let auth;
    if let Some(token) = bearer {
        auth = format!("Bearer {token}");
        r = r.header("Authorization", auth.as_str());
    }
    let reply = r.send(body).map_err(|e| e.to_string())?;
    let (parts, body) = reply.into_parts();
    let mut out = Vec::new();
    body.into_reader().take(limit as u64 + 1).read_to_end(&mut out).map_err(|e| e.to_string())?;
    if out.len() > limit { return Err("The answer was larger than expected.".into()); }
    Ok(Reply { status: parts.status.as_u16(), headers: parts.headers, body: out })
}
