struct Reply {body:Vec<u8>}
fn parse(mut r:Reply)->Result<Vec<u8>,String>{
            let input = std::str::from_utf8(&r.body).map_err(|_| "Invalid domain list".to_owned())?;
            if !input.starts_with("# Title: Online Malicious Domains") { return Err("Wrong domain list".into()); }
            let mut rules = String::from("! URLhaus domains\n");
            let mut count = 0;
            for domain in input.lines().map(str::trim) {
                if domain.is_empty() || domain.starts_with('#') { continue; }
                if domain.len() > 253 || !domain.contains('.') || !domain.split('.').all(|s| !s.is_empty() && s.len() <= 63 && s.bytes().all(|b| b.is_ascii_alphanumeric() || b==b'-')) { continue; }
                rules.push_str(&format!("||{domain}^\n"));
                count += 1;
            }
            if count < 10 { return Err("Incomplete domain list".into()); }
            r.body = rules.into_bytes();

 Ok(r.body)
}
fn main(){
 std::fs::write("rust.txt",parse(Reply{body:std::fs::read("domains").unwrap()}).unwrap()).unwrap();
 for bad in ["<html>Login","# Title: Online Malicious Domains\nbad.test\n"] {assert!(parse(Reply{body:bad.as_bytes().to_vec()}).is_err())}
}