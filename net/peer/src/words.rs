//! What may be in a line from another player. The game draws these letters, and nothing else gets to it.

pub const MOST_LINE: usize = 4000;
pub const MOST_NAME: usize = 24;
pub const MOST_TITLE: usize = 40;
pub const MOST_TEXT: usize = 160;

/// One's own words: what cannot be shown is left out.
pub fn clean(text: &str, most: usize) -> String {
    let mut out = String::new();
    for word in text.split_whitespace() {
        let word: String = word.chars().filter(|c| c.is_ascii_graphic()).collect();
        if !word.is_empty() {
            out += if out.is_empty() { "" } else { " " };
            out += &word;
        }
    }
    out.truncate(most);
    out.trim_end().to_string()
}
/// Another's: they have been cleaned already, or that player's program is not ours.
pub fn is_clean(text: &str, most: usize) -> bool {
    !text.is_empty() && clean(text, most) == text
}

/// A version of the game, as `made` in a run.
pub fn is_version(text: &str) -> bool {
    (1..=60).contains(&text.len()) && text.bytes().all(|c| c.is_ascii_alphanumeric() || b"._-".contains(&c))
}

/// The stage that is played; 0 0 = none.
pub fn place(level: &str, stage: &str) -> Option<(u8, u8)> {
    let place = (level.parse().ok()?, stage.parse().ok()?);
    (place == (0, 0) || evil_run::place_ok(place.0, place.1)).then_some(place)
}
pub fn yes(word: &str) -> Option<bool> {
    match word {
        "0" => Some(false),
        "1" => Some(true),
        _ => None,
    }
}
