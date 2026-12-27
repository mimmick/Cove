//! Reads uBlock-style lists: conditional sections, and which of them apply to this app.

/// What Cove can do, in the words filter lists use for it.
fn has(name: &str) -> bool {
    matches!(name, "true" | "ext_ublock" | "env_chromium" | "env_mobile" | "cap_user_stylesheet")
}

fn holds(expression: &str) -> bool {
    expression.split("||").any(|part| {
        part.split("&&").all(|term| {
            let term = term.trim().trim_matches(|c| c == '(' || c == ')').trim();
            match term.strip_prefix('!') {
                Some(rest) => !has(rest.trim().trim_matches(|c| c == '(' || c == ')')),
                None => has(term),
            }
        })
    })
}

/// Drops the lines inside `!#if` sections that are meant for other blockers.
pub fn applicable(text: &str) -> String {
    let mut out = String::with_capacity(text.len());
    // One entry for each open section: whether it applies, and whether everything around it does.
    let mut open: Vec<(bool, bool)> = Vec::new();
    for line in text.lines() {
        let trimmed = line.trim();
        let live = open.last().is_none_or(|&(own, around)| own && around);
        if let Some(expression) = trimmed.strip_prefix("!#if ") {
            open.push((holds(expression), live));
        } else if trimmed == "!#else" {
            if let Some(section) = open.last_mut() {
                section.0 = !section.0;
            }
        } else if trimmed == "!#endif" {
            open.pop();
        } else if live && !trimmed.is_empty() && !trimmed.starts_with("! ") {
            out.push_str(trimmed);
            out.push('\n');
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn sections() {
        let text = "a\n!#if env_mv3\nb\n!#else\nc\n!#if !cap_html_filtering && env_chromium\nd\n!#endif\n!#endif\n! note\n!#if (env_firefox || ext_ublock)\ne\n!#endif\nf";
        assert_eq!(applicable(text), "a\nc\nd\ne\nf\n");
        assert_eq!(applicable("!#if false\n!#if true\nx\n!#endif\n!#else\ny\n!#endif"), "y\n");
    }
}
