//! Header-structure guard for the public C ABI headers in `include/`.
//!
//! Evidence class: STRUCTURAL_ONLY. This guard reads every header under
//! `include/` and checks the structural invariants recorded in
//! `docs/HEADER_INVARIANTS.md` plus a per-file expectation table:
//!
//!   * the include guard name is derived from the file name and matches the
//!     actual first line, `#define` line and final `#endif`;
//!   * every `*_v1.h` defines at least one macro whose name contains `V1`,
//!     and every `*_MAJOR` macro is paired with a `*_MINOR` macro;
//!   * `extern "C"` presence matches the per-file spec in both directions
//!     (a header gaining or losing it fails until the spec is updated);
//!   * every listed version macro is actually defined in that header;
//!   * text hygiene: valid UTF-8, no BOM, no CRLF, no tabs, no trailing
//!     whitespace, exactly one final newline, non-empty.
//!
//! The guard is FAIL-CLOSED: a header in `include/` with no spec entry fails,
//! and a spec entry whose file is missing fails.
//!
//! Limits: it does not preprocess, compile or link anything, so it proves
//! nothing about C correctness, symbol visibility or cross-language ABI
//! layout; and it checks `extern "C"` and macro presence textually, so a
//! macro inside a comment could in principle satisfy it. Run from the repo
//! root: `rustc --edition=2021 -D warnings --test tools/abi_header_guard.rs
//! -o t && ./t` for the unit tests, and `./guard --all` for the real sweep.

use std::env;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::ExitCode;

/// Per-file expectation: the include-guard name is derived from `file`
/// (upper-snake, `.` -> `_`); `extern_c` says whether the header must carry
/// `extern "C"` (both directions are checked); `version_macros` are macros
/// that must each be defined in this header.
struct HeaderSpec {
    file: &'static str,
    extern_c: bool,
    version_macros: &'static [&'static str],
}

/// The expectation table. Adding a header under `include/` without an entry
/// here fails the sweep: new public headers are an explicit decision.
const SPECS: &[HeaderSpec] = &[
    HeaderSpec {
        file: "attoxp_counter_engine_v1.h",
        // Known exception, tracked as an issue: the engine header is the one
        // header with no extern "C" and no version macros.
        extern_c: false,
        version_macros: &[],
    },
    HeaderSpec {
        file: "attoxp_guest_abi_v1.h",
        extern_c: true,
        version_macros: &["AXP_GUEST_ABI_MAJOR", "AXP_GUEST_ABI_MINOR"],
    },
    HeaderSpec {
        file: "attoxp_ui_abi_v1.h",
        extern_c: true,
        version_macros: &["ATTOXP_UI_MAJOR", "ATTOXP_UI_MINOR"],
    },
    HeaderSpec {
        file: "attoxp_wire_v1.h",
        // Known exception, tracked as an issue: the wire header has extern "C"
        // but no version macros of its own.
        extern_c: true,
        version_macros: &[],
    },
];

fn guard_name_for(file: &str) -> String {
    let mut name = String::new();
    for c in file.chars() {
        if c == '.' || c == '-' {
            name.push('_');
        } else {
            name.push(c.to_ascii_uppercase());
        }
    }
    name
}

/// Split file content into lines, rejecting a BOM. CRLF and tabs are NOT
/// rejected here; the hygiene check does that, so structural checks can run
/// on a file with line-ending debt without double-reporting it.
fn lines_of(content: &str) -> Result<Vec<&str>, String> {
    if content.starts_with('\u{feff}') {
        return Err("byte-order mark present".to_string());
    }
    Ok(content.split('\n').collect::<Vec<&str>>())
        .map(|mut lines: Vec<&str>| {
            // A trailing newline produces one empty tail element; drop it so
            // "last line" means the last real source line.
            if lines.last() == Some(&"") {
                lines.pop();
            }
            lines
        })
}

/// Check one header against its spec. Returns one string per violation.
fn check_header(spec: &HeaderSpec, content: &str) -> Vec<String> {
    let mut problems = Vec::new();
    let expected_guard = guard_name_for(spec.file);

    if content.is_empty() {
        problems.push("header is empty".to_string());
        return problems;
    }
    if content.contains('\r') {
        problems.push("CRLF or carriage return present".to_string());
    }
    if content.contains('\t') {
        problems.push("tab character present".to_string());
    }
    if !content.ends_with('\n') {
        problems.push("missing final newline".to_string());
    }
    if content.ends_with("\n\n") {
        problems.push("file ends with a blank line".to_string());
    }

    let lines = lines_of(content).unwrap_or_default();
    for (i, line) in lines.iter().enumerate() {
        if line.ends_with(' ') || line.ends_with('\t') {
            problems.push(format!("trailing whitespace on line {}", i + 1));
        }
    }

    // Include guard: line 1 #ifndef, line 2 #define, last line #endif, all
    // naming the derived guard.
    let want_ifndef = format!("#ifndef {}", expected_guard);
    let want_define = format!("#define {}", expected_guard);
    if lines.is_empty() || lines[0].trim_end() != want_ifndef {
        problems.push(format!(
            "line 1 is not `{}`",
            want_ifndef
        ));
    }
    if lines.len() < 2 || lines[1].trim_end() != want_define {
        problems.push(format!(
            "line 2 is not `{}`",
            want_define
        ));
    }
    if lines.last().map(|l| l.trim_end()) != Some("#endif") {
        problems.push("last line is not `#endif`".to_string());
    }

    // Version-macro presence.
    for mac in spec.version_macros {
        if !defines_macro(content, mac) {
            problems.push(format!("expected version macro `{}` is not defined", mac));
        }
    }

    // extern "C" in both directions.
    let has_extern_c = content.contains("extern \"C\"");
    if spec.extern_c && !has_extern_c {
        problems.push("expected `extern \"C\"` block is missing".to_string());
    }
    if !spec.extern_c && has_extern_c {
        problems.push("`extern \"C\"` present but not expected by the spec".to_string());
    }

    // Any *_v1.h must define at least one macro containing V1.
    if spec.file.ends_with("_v1.h") {
        let defines_versioned = defined_macro_names(content)
            .iter()
            .any(|name| name.contains("V1"));
        if !defines_versioned {
            problems.push("no macro containing `V1` is defined".to_string());
        }
    }

    // MAJOR/MINOR pairing across all defined macros in this header.
    let names = defined_macro_names(content);
    for name in &names {
        if let Some(stem) = name.strip_suffix("_MAJOR") {
            let minor = format!("{}_MINOR", stem);
            if !names.contains(&minor) {
                problems.push(format!("`{}` has no paired `{}`", name, minor));
            }
        }
    }

    problems
}

/// True when the content contains `#define <name>` (word-boundary style:
/// followed by a non-identifier character or end of line).
fn defines_macro(content: &str, name: &str) -> bool {
    for line in lines_of(content).unwrap_or_default() {
        let trimmed = line.trim_start();
        if let Some(rest) = trimmed.strip_prefix("#define ") {
            let rest = rest.trim_start();
            if let Some(after) = rest.strip_prefix(name) {
                let boundary_ok = match after.chars().next() {
                    None => true,
                    Some(c) => !(c.is_alphanumeric() || c == '_'),
                };
                if boundary_ok {
                    return true;
                }
            }
        }
    }
    false
}

/// Every macro name defined at column 0 via `#define NAME` in the content.
fn defined_macro_names(content: &str) -> Vec<String> {
    let mut names = Vec::new();
    for line in lines_of(content).unwrap_or_default() {
        let trimmed = line.trim_start();
        if let Some(rest) = trimmed.strip_prefix("#define ") {
            let mut name = String::new();
            for c in rest.chars() {
                if c.is_alphanumeric() || c == '_' {
                    name.push(c);
                } else {
                    break;
                }
            }
            if !name.is_empty() {
                names.push(name);
            }
        }
    }
    names
}

fn list_headers(include_dir: &Path) -> Result<Vec<String>, String> {
    let read = fs::read_dir(include_dir).map_err(|e| format!("read {}: {}", include_dir.display(), e))?;
    let mut names = Vec::new();
    for entry in read {
        let entry = entry.map_err(|e| e.to_string())?;
        if entry.file_type().map_err(|e| e.to_string())?.is_file() {
            let name = entry.file_name().to_string_lossy().into_owned();
            names.push(name);
        }
    }
    names.sort();
    Ok(names)
}

fn check_all(include_dir: &Path) -> (Vec<String>, usize) {
    let mut failures = Vec::new();
    let headers = match list_headers(include_dir) {
        Ok(h) => h,
        Err(e) => return (vec![e], 0),
    };

    for spec in SPECS {
        if !headers.iter().any(|h| h == spec.file) {
            failures.push(format!(
                "{}: spec entry exists but the file is missing",
                spec.file
            ));
        }
    }
    for name in &headers {
        if !SPECS.iter().any(|s| s.file == name) {
            failures.push(format!(
                "{}: header has no spec entry (add one to keep the sweep closed)",
                name
            ));
        }
    }

    for spec in SPECS {
        let path = include_dir.join(spec.file);
        if !path.is_file() {
            continue;
        }
        let content = match fs::read_to_string(&path) {
            Ok(c) => c,
            Err(e) => {
                failures.push(format!("{}: unreadable ({})", spec.file, e));
                continue;
            }
        };
        for problem in check_header(spec, &content) {
            failures.push(format!("{}: {}", spec.file, problem));
        }
    }

    (failures, headers.len())
}

fn run() -> ExitCode {
    let include_dir = PathBuf::from("include");
    let (failures, count) = check_all(&include_dir);
    if !failures.is_empty() {
        for failure in &failures {
            println!("FAIL {}", failure);
        }
        println!("ATTOXP_ABI_HEADER_GUARD_FAIL failures={}", failures.len());
        return ExitCode::FAILURE;
    }
    println!(
        "ATTOXP_ABI_HEADER_GUARD_PASS headers={} extern_c_expected={} checks=textual+structural",
        count,
        SPECS.iter().filter(|s| s.extern_c).count()
    );
    ExitCode::SUCCESS
}

fn main() -> ExitCode {
    let args: Vec<String> = env::args().skip(1).collect();
    match args.as_slice() {
        [] => run(),
        [flag] if flag == "--all" => run(),
        _ => {
            eprintln!("usage: abi_header_guard --all   (run from the repo root)");
            ExitCode::FAILURE
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn write_temp(name: &str, content: &str) -> PathBuf {
        let path = env::temp_dir().join(format!("abi-header-guard-{}", name));
        fs::write(&path, content).expect("write temp header");
        path
    }

    fn good_header() -> String {
        let mut out = String::new();
        out.push_str("#ifndef AAT_EXAMPLE_V1_H\n");
        out.push_str("#define AAT_EXAMPLE_V1_H\n");
        out.push_str("#include <stdint.h>\n");
        out.push_str("#define AAT_EXAMPLE_V1_MAJOR 1\n");
        out.push_str("#define AAT_EXAMPLE_V1_MINOR 0\n");
        out.push_str("#ifdef __cplusplus\n");
        out.push_str("extern \"C\" {\n");
        out.push_str("#endif\n");
        out.push_str("int aat_example(int x);\n");
        out.push_str("#ifdef __cplusplus\n");
        out.push_str("}\n");
        out.push_str("#endif\n");
        out
    }

    #[test]
    fn guard_name_is_derived_from_file_name() {
        assert_eq!(guard_name_for("attoxp_wire_v1.h"), "ATTOXP_WIRE_V1_H");
        assert_eq!(guard_name_for("a_b-c_v2.h"), "A_B_C_V2_H");
    }

    #[test]
    fn accepts_a_well_formed_header() {
        let spec = HeaderSpec {
            file: "aat_example_v1.h",
            extern_c: true,
            version_macros: &["AAT_EXAMPLE_V1_MAJOR", "AAT_EXAMPLE_V1_MINOR"],
        };
        let problems = check_header(&spec, &good_header());
        assert!(problems.is_empty(), "unexpected problems: {:?}", problems);
    }

    #[test]
    fn rejects_missing_extern_c_when_expected() {
        let spec = HeaderSpec {
            file: "aat_example_v1.h",
            extern_c: true,
            version_macros: &[],
        };
        let content = good_header().replace("extern \"C\" {", "/* linkage removed */ {");
        let problems = check_header(&spec, &content);
        assert!(problems.iter().any(|p| p.contains("extern")), "{:?}", problems);
    }

    #[test]
    fn rejects_unexpected_extern_c() {
        let spec = HeaderSpec {
            file: "aat_example_v1.h",
            extern_c: false,
            version_macros: &[],
        };
        let problems = check_header(&spec, &good_header());
        assert!(
            problems.iter().any(|p| p.contains("not expected")),
            "{:?}",
            problems
        );
    }

    #[test]
    fn rejects_missing_version_macro() {
        let spec = HeaderSpec {
            file: "aat_example_v1.h",
            extern_c: true,
            version_macros: &["AAT_EXAMPLE_V1_MAJOR", "AAT_EXAMPLE_V1_PATCH"],
        };
        let problems = check_header(&spec, &good_header());
        assert!(
            problems.iter().any(|p| p.contains("AAT_EXAMPLE_V1_PATCH")),
            "{:?}",
            problems
        );
    }

    #[test]
    fn rejects_wrong_include_guard() {
        let spec = HeaderSpec {
            file: "aat_example_v1.h",
            extern_c: true,
            version_macros: &[],
        };
        let content = good_header().replace("AAT_EXAMPLE_V1_H", "AAT_WRONG_V1_H");
        let problems = check_header(&spec, &content);
        assert!(problems.len() >= 2, "{:?}", problems);
    }

    #[test]
    fn rejects_crlf_and_tabs_and_trailing_space() {
        let spec = HeaderSpec {
            file: "aat_example_v1.h",
            extern_c: true,
            version_macros: &[],
        };
        let content = format!("{}\r\nint x; \t\n", good_header());
        let problems = check_header(&spec, &content);
        assert!(problems.iter().any(|p| p.contains("CRLF")), "{:?}", problems);
        assert!(problems.iter().any(|p| p.contains("tab")), "{:?}", problems);
        assert!(
            problems.iter().any(|p| p.contains("trailing whitespace")),
            "{:?}",
            problems
        );
    }

    #[test]
    fn rejects_missing_final_newline() {
        let spec = HeaderSpec {
            file: "aat_example_v1.h",
            extern_c: true,
            version_macros: &[],
        };
        let content = good_header().trim_end().to_string();
        let problems = check_header(&spec, &content);
        assert!(
            problems.iter().any(|p| p.contains("final newline")),
            "{:?}",
            problems
        );
    }

    #[test]
    fn rejects_unpaired_major_macro() {
        let spec = HeaderSpec {
            file: "aat_example_v1.h",
            extern_c: true,
            version_macros: &[],
        };
        let content = good_header().replace("#define AAT_EXAMPLE_V1_MINOR 0\n", "");
        let problems = check_header(&spec, &content);
        assert!(
            problems.iter().any(|p| p.contains("no paired")),
            "{:?}",
            problems
        );
    }

    #[test]
    fn rejects_v1_header_without_any_v1_macro() {
        let spec = HeaderSpec {
            file: "aat_example_v1.h",
            extern_c: true,
            version_macros: &[],
        };
        let content = good_header()
            .replace("AAT_EXAMPLE_V1_H", "AAT_EXAMPLE_H")
            .replace("#define AAT_EXAMPLE_V1_MAJOR 1\n", "#define AAT_EXAMPLE_X 1\n")
            .replace("#define AAT_EXAMPLE_V1_MINOR 0\n", "#define AAT_EXAMPLE_Y 0\n");
        let problems = check_header(&spec, &content);
        assert!(
            problems.iter().any(|p| p.contains("V1")),
            "{:?}",
            problems
        );
    }

    #[test]
    fn sweep_is_closed_over_specs_and_directory() {
        // The real include/ directory must match the spec table exactly:
        // every header listed, every spec present, no unlisted files.
        let headers = list_headers(Path::new("include")).expect("read include/");
        for spec in SPECS {
            assert!(
                headers.iter().any(|h| h == spec.file),
                "spec entry {} has no file",
                spec.file
            );
        }
        for name in &headers {
            assert!(
                SPECS.iter().any(|s| s.file == name),
                "header {} has no spec entry",
                name
            );
        }
        // And every spec must pass on the real file.
        for spec in SPECS {
            let content = fs::read_to_string(Path::new("include").join(spec.file))
                .unwrap_or_else(|e| panic!("read {}: {}", spec.file, e));
            let problems = check_header(spec, &content);
            assert!(problems.is_empty(), "{}: {:?}", spec.file, problems);
        }
        // Temp-file round trip proves the harness writes and reads.
        let path = write_temp("roundtrip.h", &good_header());
        let content = fs::read_to_string(&path).expect("read back");
        assert!(content.starts_with("#ifndef AAT_EXAMPLE_V1_H"));
        fs::remove_file(&path).ok();
    }
}
