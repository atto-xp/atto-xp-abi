//! Deterministic source mutation fixture helper; no proof claim.
use std::{env, fs};
fn mutate(input: &str, old: &str, new: &str) -> Result<String, String> {
    if old.is_empty() || old == new || input.matches(old).count() != 1 {
        return Err("expected exactly one changed source anchor".into());
    }
    Ok(input.replacen(old, new, 1))
}
fn main() -> Result<(), String> {
    let args: Vec<String> = env::args().skip(1).collect();
    let [source, dest, old, new] = args.as_slice() else {
        return Err("usage: exact_source_mutation SOURCE DEST OLD NEW".into());
    };
    let input = fs::read_to_string(source).map_err(|e| e.to_string())?;
    let output = mutate(&input, old, new)?;
    fs::write(dest, output).map_err(|e| e.to_string())
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn exact_multiline_change_preserves_other_bytes() {
        assert_eq!(mutate("before\n  a\n  b\nafter\n", "  a\n  b\n", "").unwrap(),
            "before\nafter\n");
    }
    #[test]
    fn absent_and_duplicate_rejected() {
        assert!(mutate("a", "b", "c").is_err());
        assert!(mutate("a a", "a", "b").is_err());
    }
    #[test]
    fn empty_and_no_change_rejected() {
        assert!(mutate("a", "", "b").is_err());
        assert!(mutate("a", "a", "a").is_err());
    }
}
