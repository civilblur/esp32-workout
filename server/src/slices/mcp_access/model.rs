//! The MCP token's pure rules: its form and its name.

use super::TOKEN_PREFIX;

/// `sibyl_mcp_` and 64 lower-case hex characters.
pub(super) fn is_mcp_token(s: &str) -> bool {
    s.strip_prefix(TOKEN_PREFIX).is_some_and(|hex| {
        hex.len() == 64
            && hex
                .bytes()
                .all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b))
    })
}

/// The name trimmed, when it is 1–64 characters and holds no control character.
pub(super) fn clean_name(s: &str) -> Option<String> {
    let name = s.trim();
    let n = name.chars().count();
    ((1..=64).contains(&n) && !name.chars().any(char::is_control)).then(|| name.to_string())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_form_is_the_prefix_and_64_lower_case_hex() {
        assert!(is_mcp_token(&format!("{TOKEN_PREFIX}{}", "a1".repeat(32))));
        assert!(!is_mcp_token(&"a1".repeat(32)));
        assert!(!is_mcp_token(&format!("{TOKEN_PREFIX}{}", "A1".repeat(32))));
        assert!(!is_mcp_token(&format!("{TOKEN_PREFIX}{}", "a1".repeat(31))));
        assert!(!is_mcp_token(&format!(
            "{TOKEN_PREFIX}{}0",
            "a1".repeat(32)
        )));
        assert!(!is_mcp_token(&format!(
            "{TOKEN_PREFIX}{}g",
            "a1".repeat(31)
        )));
    }

    #[test]
    fn names_are_trimmed_and_checked() {
        assert_eq!(clean_name("  Claude  ").as_deref(), Some("Claude"));
        assert_eq!(
            clean_name(&"é".repeat(64)).map(|n| n.chars().count()),
            Some(64)
        );
        for bad in ["", "   ", &"x".repeat(65), "a\u{0007}b", "a\nb"] {
            assert_eq!(clean_name(bad), None, "{bad:?}");
        }
    }
}
