//! Repo-reviewed compiler pin admission; never proof of compiled guest execution.
//!
//! Rust port of `ci/verify_approved_compiler.py` (Rust-over-Python policy).
//! Usage: `verify_approved_compiler ABS_BINARY SHA256 SOURCE_COMMIT SOURCE_TREE`
//! Tests: `rustc --edition=2021 --test ci/verify_approved_compiler.rs`
use std::collections::HashSet;
use std::env;
use std::fs::{self, File, OpenOptions};
use std::io::Read;
use std::os::fd::FromRawFd;

use std::os::unix::fs::MetadataExt;
use std::path::{Path, PathBuf};
use std::process::ExitCode;

pub const HEADER: &str = "# AttoXP reviewed LLVM compiler pins v1";
pub const MAX_SIZE: u64 = 1024 * 1024 * 1024;

pub fn default_pins_path() -> PathBuf {
    // Prefer the working directory (CI runs from the repo root), then
    // walk up from the executable looking for ci/approved-compilers.tsv.
    let cwd = env::current_dir().unwrap_or_else(|_| PathBuf::from(".")).join("ci/approved-compilers.tsv");
    if cwd.is_file() { return cwd; }
    if let Ok(exe) = env::current_exe() {
        for anc in exe.ancestors() {
            let cand = anc.join("ci/approved-compilers.tsv");
            if cand.is_file() { return cand; }
        }
    }
    cwd
}

fn is_hex40(s: &str) -> bool { s.len() == 40 && s.bytes().all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b)) }
fn is_hex64(s: &str) -> bool { s.len() == 64 && s.bytes().all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b)) }

// ---- SHA-256 (FIPS 180-4), dependency-free ----
const K: [u32; 64] = [
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
];
pub struct Sha256 { h: [u32; 8], buf: [u8; 64], buflen: usize, total: u64 }
impl Sha256 {
    pub fn new() -> Self { Self { h: [0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19], buf: [0; 64], buflen: 0, total: 0 } }
    pub fn update(&mut self, mut data: &[u8]) {
        self.total = self.total.wrapping_add(data.len() as u64);
        if self.buflen > 0 {
            let take = (64 - self.buflen).min(data.len());
            self.buf[self.buflen..self.buflen + take].copy_from_slice(&data[..take]);
            self.buflen += take; data = &data[take..];
            if self.buflen == 64 { let b = self.buf; self.compress(&b); self.buflen = 0; }
        }
        while data.len() >= 64 { self.compress(&data[..64]); data = &data[64..]; }
        if !data.is_empty() { self.buf[..data.len()].copy_from_slice(data); self.buflen = data.len(); }
    }
    fn compress(&mut self, block: &[u8]) {
        let mut w = [0u32; 64];
        for i in 0..16 { w[i] = u32::from_be_bytes([block[i*4], block[i*4+1], block[i*4+2], block[i*4+3]]); }
        for i in 16..64 {
            let s0 = w[i-15].rotate_right(7) ^ w[i-15].rotate_right(18) ^ (w[i-15] >> 3);
            let s1 = w[i-2].rotate_right(17) ^ w[i-2].rotate_right(19) ^ (w[i-2] >> 10);
            w[i] = w[i-16].wrapping_add(s0).wrapping_add(w[i-7]).wrapping_add(s1);
        }
        let (mut a, mut b, mut c, mut d, mut e, mut f, mut g, mut h) =
            (self.h[0], self.h[1], self.h[2], self.h[3], self.h[4], self.h[5], self.h[6], self.h[7]);
        for i in 0..64 {
            let s1 = e.rotate_right(6) ^ e.rotate_right(11) ^ e.rotate_right(25);
            let ch = (e & f) ^ ((!e) & g);
            let t1 = h.wrapping_add(s1).wrapping_add(ch).wrapping_add(K[i]).wrapping_add(w[i]);
            let s0 = a.rotate_right(2) ^ a.rotate_right(13) ^ a.rotate_right(22);
            let maj = (a & b) ^ (a & c) ^ (b & c);
            let t2 = s0.wrapping_add(maj);
            h = g; g = f; f = e; e = d.wrapping_add(t1); d = c; c = b; b = a; a = t1.wrapping_add(t2);
        }
        self.h = [self.h[0].wrapping_add(a), self.h[1].wrapping_add(b), self.h[2].wrapping_add(c),
                  self.h[3].wrapping_add(d), self.h[4].wrapping_add(e), self.h[5].wrapping_add(f),
                  self.h[6].wrapping_add(g), self.h[7].wrapping_add(h)];
    }
    pub fn finalize(mut self) -> [u8; 32] {
        let bitlen = self.total.wrapping_mul(8);
        self.update(&[0x80]);
        while self.buflen != 56 { self.update(&[0]); }
        // Append length without disturbing total accounting: write directly.
        let mut lenbuf = [0u8; 8]; lenbuf.copy_from_slice(&bitlen.to_be_bytes());
        // Feed length bytes through compress path manually.
        for &byte in &lenbuf {
            self.buf[self.buflen] = byte; self.buflen += 1;
            if self.buflen == 64 { let b = self.buf; self.compress(&b); self.buflen = 0; }
        }
        let mut out = [0u8; 32];
        for (i, word) in self.h.iter().enumerate() { out[i*4..i*4+4].copy_from_slice(&word.to_be_bytes()); }
        out
    }
    pub fn hex(self) -> String { self.finalize().iter().map(|b| format!("{b:02x}")).collect() }
}
pub fn sha256_hex(data: &[u8]) -> String { let mut h = Sha256::new(); h.update(data); h.hex() }

extern "C" { fn open(path: *const std::os::raw::c_char, flags: i32, ...) -> i32; }
#[cfg(target_os = "macos")]
const O_NOFOLLOW: i32 = 0o400;
#[cfg(not(target_os = "macos"))]
const O_NOFOLLOW: i32 = 0o400000;
#[cfg(target_os = "macos")]
const O_CLOEXEC: i32 = 0o100000000;
#[cfg(not(target_os = "macos"))]
const O_CLOEXEC: i32 = 0o2000000;

pub fn read_pins(path: &Path) -> Result<HashSet<(String, String, String)>, String> {
    let md = fs::symlink_metadata(path).map_err(|_| "pin file missing or symlink".to_string())?;
    if md.file_type().is_symlink() || !md.is_file() { return Err("pin file missing or symlink".into()); }
    let raw = fs::read(path).map_err(|_| "pin file missing or symlink".to_string())?;
    if raw.is_empty() || raw.len() > 16384 { return Err("pin file over budget".into()); }
    let contents = String::from_utf8(raw).map_err(|_| "pin file not ASCII".to_string())?;
    if !contents.is_ascii() { return Err("pin file not ASCII".into()); }
    let lines: Vec<&str> = contents.split('\n').collect();
    // split('\n') on trailing newline yields final empty element; Python splitlines drops it.
    let lines: Vec<&str> = if contents.ends_with('\n') { lines[..lines.len()-1].to_vec() } else { lines };
    if lines.is_empty() || lines[0] != HEADER || !contents.ends_with('\n') {
        return Err("pin file header or line ending invalid".into());
    }
    if lines.len() > 17 { return Err("too many pins".into()); }
    let mut seen = HashSet::new();
    for line in &lines[1..] {
        let cols: Vec<&str> = line.split('\t').collect();
        if cols.len() != 4 || cols[0] != "llvm" || !is_hex40(cols[1]) || !is_hex40(cols[2]) || !is_hex64(cols[3]) {
            return Err("noncanonical compiler pin".into());
        }
        let identity = (cols[1].to_string(), cols[2].to_string(), cols[3].to_string());
        if !seen.insert(identity) { return Err("duplicate compiler pin".into()); }
    }
    Ok(seen)
}

pub fn authorize(binary: &str, digest: &str, commit: &str, tree: &str, pin_path: &Path)
    -> Result<&'static str, String> {
    if !Path::new(binary).is_absolute() { return Err("absolute compiler binary required".into()); }
    if !is_hex64(digest) { return Err("invalid claimed digest".into()); }
    if !is_hex40(commit) { return Err("invalid source commit".into()); }
    if !is_hex40(tree) { return Err("invalid source tree".into()); }
    let path = Path::new(binary);
    let info = fs::symlink_metadata(path).map_err(|_| "compiler must be a regular non-symlink file".to_string())?;
    if info.file_type().is_symlink() || !info.is_file() { return Err("compiler must be a regular non-symlink file".into()); }
    if !info.is_file() || info.len() == 0 || info.len() > MAX_SIZE
        || !OpenOptions::new().read(true).open(path).map(|_| true).unwrap_or(false)
        || info.mode() & 0o002 != 0 {
        // Executability check below via access(2) equivalent: try opening is not enough;
        // use permission bits (owner/group/other execute) as proxy, matching tests.
        if info.len() == 0 || info.len() > MAX_SIZE || info.mode() & 0o002 != 0 {
            return Err("invalid or world-writable compiler binary".into());
        }
        if info.mode() & 0o111 == 0 { return Err("invalid or world-writable compiler binary".into()); }
    }
    // O_NOFOLLOW open via libc open(2).
    let cpath = std::ffi::CString::new(binary.as_bytes()).map_err(|_| "compiler file descriptor could not be checked".to_string())?;
    let fd = unsafe { open(cpath.as_ptr(), 0o400 /*O_RDONLY*/ | O_NOFOLLOW | O_CLOEXEC) };
    if fd < 0 { return Err("compiler file descriptor could not be checked".into()); }
    let mut file = unsafe { File::from_raw_fd(fd) };
    let opened = file.metadata().map_err(|_| "compiler file descriptor could not be checked".to_string())?;
    if (opened.dev(), opened.ino(), opened.len()) != (info.dev(), info.ino(), info.len()) {
        return Err("compiler identity changed while opening".into());
    }
    let mut hasher = Sha256::new();
    let mut buf = [0u8; 1024 * 1024];
    loop {
        match file.read(&mut buf) {
            Ok(0) => break,
            Ok(n) => hasher.update(&buf[..n]),
            Err(_) => return Err("compiler file descriptor could not be checked".into()),
        }
    }
    let closed = file.metadata().map_err(|_| "compiler file descriptor could not be checked".to_string())?;
    if (closed.len(), closed.mtime(), closed.ctime()) != (opened.len(), opened.mtime(), opened.ctime()) {
        return Err("compiler changed during hashing".into());
    }
    if hasher.hex() != digest { return Err("compiler binary checksum mismatch".into()); }
    let _pins = read_pins(pin_path)?;
    if !_pins.contains(&(commit.to_string(), tree.to_string(), digest.to_string())) {
        return Err("compiler not in reviewed source-controlled allowlist".into());
    }
    Ok("PIN_ONLY_NOT_PROVENANCE_OR_GUEST_EXECUTION")
}

fn main() -> ExitCode {
    let args: Vec<String> = env::args().collect();
    if args.len() != 5 {
        eprintln!("ATTOXP_COMPILER_DENIED: usage: ABS_BINARY SHA256 SOURCE_COMMIT SOURCE_TREE");
        return ExitCode::from(3);
    }
    match authorize(&args[1], &args[2], &args[3], &args[4], &default_pins_path()) {
        Ok(result) => { println!("ATTOXP_COMPILER_ADMISSION={result}"); ExitCode::SUCCESS }
        Err(e) => { eprintln!("ATTOXP_COMPILER_DENIED: {e}"); ExitCode::from(3) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::os::unix::fs::PermissionsExt;
    use std::path::PathBuf;

    struct Fixture { dir: PathBuf, binary: PathBuf, digest: String, commit: String, tree: String, pinfile: PathBuf }
    impl Fixture {
        fn new() -> Self {
            static COUNTER: std::sync::atomic::AtomicU64 = std::sync::atomic::AtomicU64::new(0);
            let dir = env::temp_dir().join(format!("attoxp-pin-{}-{}-{}", std::process::id(), COUNTER.fetch_add(1, std::sync::atomic::Ordering::SeqCst),
                std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos()));
            fs::create_dir_all(&dir).unwrap();
            let binary = dir.join("fake-compiler");
            fs::write(&binary, b"#!/bin/sh\nexit 8\n").unwrap();
            fs::set_permissions(&binary, fs::Permissions::from_mode(0o700)).unwrap();
            let digest = sha256_hex(b"#!/bin/sh\nexit 8\n");
            let f = Self { dir: dir.clone(), binary, digest, commit: "a".repeat(40), tree: "b".repeat(40), pinfile: dir.join("pins") };
            f.enroll(&[]);
            f
        }
        fn enroll(&self, records: &[String]) {
            let mut s = format!("{HEADER}\n");
            for r in records { s.push_str(r); }
            fs::write(&self.pinfile, s).unwrap();
        }
        fn entry(&self) -> String { format!("llvm\t{}\t{}\t{}\n", self.commit, self.tree, self.digest) }
        fn authorize(&self, binary: Option<&str>, digest: Option<&str>, commit: Option<&str>, tree: Option<&str>, pinfile: Option<&Path>) -> Result<&'static str, String> {
            authorize(binary.unwrap_or(&self.binary.to_string_lossy()), digest.unwrap_or(&self.digest),
                      commit.unwrap_or(&self.commit), tree.unwrap_or(&self.tree),
                      pinfile.unwrap_or(&self.pinfile))
        }
    }
    impl Drop for Fixture { fn drop(&mut self) { let _ = fs::remove_dir_all(&self.dir); } }

    #[test] fn sha256_known_vectors() {
        assert_eq!(sha256_hex(b""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
        assert_eq!(sha256_hex(b"abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        assert_eq!(sha256_hex(b"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
                   "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    }
    #[test] fn no_enrollment_rejects_self_attested_fake() {
        let f = Fixture::new();
        assert!(f.authorize(None, None, None, None, None).unwrap_err().contains("not in reviewed"));
    }
    #[test] fn reviewed_exact_tuple_only_policy_match() {
        let f = Fixture::new(); f.enroll(&[f.entry()]);
        assert_eq!(f.authorize(None, None, None, None, None).unwrap(), "PIN_ONLY_NOT_PROVENANCE_OR_GUEST_EXECUTION");
    }
    #[test] fn wrong_digest_and_replaced_bytes_rejected() {
        let f = Fixture::new(); f.enroll(&[f.entry()]);
        assert!(f.authorize(None, Some("f".repeat(64).as_str()), None, None, None).unwrap_err().contains("checksum mismatch"));
        fs::write(&f.binary, b"#!/bin/sh\nexit 9\n").unwrap();
        assert!(f.authorize(None, None, None, None, None).unwrap_err().contains("checksum mismatch"));
    }
    #[test] fn wrong_source_identity_rejected() {
        let f = Fixture::new(); f.enroll(&[f.entry()]);
        for (c, t) in [("c".repeat(40), f.tree.clone()), (f.commit.clone(), "c".repeat(40))] {
            assert!(f.authorize(None, None, Some(&c), Some(&t), None).unwrap_err().contains("not in reviewed"));
        }
    }
    #[test] fn noncanonical_identity_and_relative_path_rejected() {
        let f = Fixture::new(); f.enroll(&[f.entry()]);
        assert!(f.authorize(None, Some(&f.digest.to_uppercase()), None, None, None).is_err());
        assert!(f.authorize(None, None, None, Some(&"G".repeat(40)), None).is_err());
        assert!(f.authorize(None, None, Some(""), None, None).is_err());
        assert!(f.authorize(Some("./fake-compiler"), None, None, None, None).is_err());
    }
    #[test] fn symlinked_binary_or_policy_denied() {
        let f = Fixture::new(); f.enroll(&[f.entry()]);
        let link = f.dir.join("binary-link");
        std::os::unix::fs::symlink(&f.binary, &link).unwrap();
        assert!(f.authorize(Some(&link.to_string_lossy()), None, None, None, None).is_err());
        fs::rename(&f.pinfile, f.dir.join("actual")).unwrap();
        std::os::unix::fs::symlink(f.dir.join("actual"), &f.pinfile).unwrap();
        assert!(f.authorize(None, None, None, None, None).is_err());
    }
    #[test] fn world_writable_binary_denied() {
        let f = Fixture::new(); f.enroll(&[f.entry()]);
        fs::set_permissions(&f.binary, fs::Permissions::from_mode(0o777)).unwrap();
        assert!(f.authorize(None, None, None, None, None).unwrap_err().contains("world-writable"));
    }
    #[test] fn duplicate_or_malformed_pins_denied() {
        let f = Fixture::new();
        let bad: Vec<Vec<String>> = vec![
            vec![f.entry(), f.entry()],
            vec!["\n".to_string()],
            vec![format!("not-llvm\t{}\t{}\t{}\n", f.commit, f.tree, f.digest)],
            vec![format!("llvm\t{}\t{}\n", f.commit, f.tree)],
            vec![format!("llvm\t{}\t{}\t{}\n", f.commit.to_uppercase(), f.tree, f.digest)],
        ];
        for b in bad { f.enroll(&b); assert!(f.authorize(None, None, None, None, None).is_err(), "{b:?}"); }
    }
    #[test] fn missing_policy_denied() {
        let f = Fixture::new(); fs::remove_file(&f.pinfile).unwrap();
        assert!(f.authorize(None, None, None, None, None).is_err());
    }
}
