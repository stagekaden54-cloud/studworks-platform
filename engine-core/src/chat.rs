//! Server-side chat filter. Standard filtered swearing is masked and is not punished.

const FILTERED: &[&str] = &["damn", "hell", "crap"];

/// Maximum chat payload accepted from a client.
pub const MAX_CHAT_CHARS: usize = 200;

/// Trim, bound, and mask filtered words. Returns `None` when the message is empty.
pub fn filter_chat(input: &str) -> Option<String> {
    let trimmed = input.trim();
    if trimmed.is_empty() {
        return None;
    }
    let bounded: String = trimmed.chars().take(MAX_CHAT_CHARS).collect();
    let mut output = String::with_capacity(bounded.len());
    for (index, word) in bounded
        .split_inclusive(|ch: char| !ch.is_ascii_alphanumeric())
        .enumerate()
    {
        let _ = index;
        let token: String = word
            .chars()
            .take_while(|ch| ch.is_ascii_alphanumeric())
            .collect();
        let rest = &word[token.len()..];
        if FILTERED
            .iter()
            .any(|filtered| token.eq_ignore_ascii_case(filtered))
        {
            output.push_str("####");
        } else {
            output.push_str(&token);
        }
        output.push_str(rest);
    }
    Some(output)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn masks_filtered_words_without_dropping_the_message() {
        assert_eq!(
            filter_chat("  hello damn world ").as_deref(),
            Some("hello #### world")
        );
    }

    #[test]
    fn rejects_empty_chat() {
        assert!(filter_chat("   ").is_none());
    }
}
