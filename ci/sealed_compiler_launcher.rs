//! Launch reviewed official ELF compiler from a sealed executable snapshot.
//!
//! Rust port of `ci/sealed_compiler_launcher.py` (Rust-over-Python policy).
//! A verified pathname can be replaced between SHA verification and exec.
//! Never execute that pathname: copy the byte-exact reviewed ELF into a
//! Linux memfd, seal it, and execute that same descriptor. Policy and
//! runtime isolation, not a proof of compiler source/reproducible provenance.
//!
//! Usage: `sealed_compiler_launcher ABS_ELF SHA256 COMMIT TREE GUEST`
//! Tests: `rustc --edition=2021 --test ci/sealed_compiler_launcher.rs`
#[allow(dead_code)]
#[path = "verify_approved_compiler.rs"]
mod pins;

use std::collections::BTreeMap;
use std::env;
use std::ffi::CString;
#[allow(unused_imports)]
use std::fs;
#[allow(unused_imports)]
use std::path::{Path, PathBuf};
#[allow(unused_imports)]
use std::process::{Command, ExitCode};
#[allow(unused_imports)]
use std::os::fd::FromRawFd;
#[allow(unused_imports)]
use std::io::Read;
#[allow(unused_imports)]
use std::os::unix::fs::{MetadataExt, PermissionsExt};

pub const MAX_SIZE: u64 = 1024 * 1024 * 1024;

#[allow(dead_code)]
extern "C" {
    fn open(path: *const std::os::raw::c_char, flags: i32, ...) -> i32;
    fn close(fd: i32) -> i32;
    fn read(fd: i32, buf: *mut std::ffi::c_void, count: usize) -> isize;
    fn write(fd: i32, buf: *const std::ffi::c_void, count: usize) -> isize;
    fn lseek(fd: i32, offset: i64, whence: i32) -> i64;
    fn fchmod(fd: i32, mode: u32) -> i32;
    fn fcntl(fd: i32, cmd: i32, ...) -> i32;
    fn memfd_create(name: *const std::os::raw::c_char, flags: u32) -> i32;
    #[cfg(target_os = "linux")]
    fn execveat(dirfd: i32, pathname: *const std::os::raw::c_char, argv: *const *const std::os::raw::c_char, envp: *const *const std::os::raw::c_char, flags: i32) -> i32;
    fn fork() -> i32;
    fn waitpid(pid: i32, status: *mut i32, options: i32) -> i32;
    fn _exit(status: i32) -> !;
}

#[cfg(target_os = "macos")]
#[allow(dead_code)]
const O_NOFOLLOW: i32 = 0o400;
#[cfg(not(target_os = "macos"))]
const O_NOFOLLOW: i32 = 0o400000;
#[cfg(target_os = "macos")]
#[allow(dead_code)]
const O_CLOEXEC: i32 = 0o100000000;
#[cfg(not(target_os = "macos"))]
const O_CLOEXEC: i32 = 0o2000000;

#[allow(dead_code)]
const MFD_CLOEXEC: u32 = 0x1;
#[allow(dead_code)]
const MFD_ALLOW_SEALING: u32 = 0x2;
#[allow(dead_code)]
const F_ADD_SEALS: i32 = 1033;
#[allow(dead_code)]
const F_GET_SEALS: i32 = 1034;
#[allow(dead_code)]
const F_SEAL_WRITE: i32 = 0x1;
#[allow(dead_code)]
const F_SEAL_SHRINK: i32 = 0x2;
#[allow(dead_code)]
const F_SEAL_GROW: i32 = 0x4;
#[allow(dead_code)]
const F_SEAL_SEAL: i32 = 0x8;

#[allow(dead_code)]
fn open_nofollow(path: &str) -> Result<i32, String> {
    let c = CString::new(path.as_bytes()).map_err(|_| "could not seal reviewed compiler".to_string())?;
    let fd = unsafe { open(c.as_ptr(), 0o400 | O_NOFOLLOW | O_CLOEXEC) };
    if fd < 0 { Err("could not seal reviewed compiler".into()) } else { Ok(fd) }
}

pub fn stage_compiler(binary: &str, digest: &str, commit: &str, tree: &str, pin_path: &Path) -> Result<i32, String> {
    pins::authorize(binary, digest, commit, tree, pin_path)?;
    #[cfg(not(target_os = "linux"))]
    return Err("Linux sealed descriptor execution is unavailable".into());
    #[cfg(target_os = "linux")]
    {
        let src = open_nofollow(binary)?;
        let mut sealed: i32 = -1;
        let result: Result<i32, String> = (|| {
            let mut src_file = unsafe { std::fs::File::from_raw_fd(src) };
            let st = src_file.metadata().map_err(|_| "could not seal reviewed compiler".to_string())?;
            if !st.is_file() || st.len() < 4 || st.len() > MAX_SIZE || st.mode() & 0o070 != 0 {
                return Err("insecure or malformed compiler source".into());
            }
            let name = CString::new("attoxp-approved-llvmc").unwrap();
            sealed = unsafe { memfd_create(name.as_ptr(), MFD_ALLOW_SEALING | MFD_CLOEXEC) };
            if sealed < 0 { return Err("could not seal reviewed compiler".into()); }
            let mut hasher = pins::Sha256::new();
            let mut size: u64 = 0;
            let mut magic: Vec<u8> = Vec::new();
            let mut buf = [0u8; 1024 * 1024];
            loop {
                let n = src_file.read(&mut buf).map_err(|_| "could not seal reviewed compiler".to_string())?;
                if n == 0 { break; }
                if magic.is_empty() { magic.extend_from_slice(&buf[..n.min(4)]); }
                size += n as u64;
                if size > MAX_SIZE { return Err("compiler exceeds staging quota".into()); }
                hasher.update(&buf[..n]);
                let mut offset = 0;
                while offset < n {
                    let written = unsafe { write(sealed, buf[offset..n].as_ptr() as *const std::ffi::c_void, n - offset) };
                    if written <= 0 { return Err("staged compiler short write".into()); }
                    offset += written as usize;
                }
            }
            let end = src_file.metadata().map_err(|_| "could not seal reviewed compiler".to_string())?;
            if (st.dev(), st.ino(), st.len(), st.mtime(), st.ctime()) != (end.dev(), end.ino(), end.len(), end.mtime(), end.ctime()) {
                return Err("compiler source changed during sealed staging".into());
            }
            if size != st.len() || hasher.hex() != digest { return Err("staged compiler digest mismatch".into()); }
            if magic != b"\x7fELF" { return Err("approved compiler is not a native ELF executable".into()); }
            if !pins::read_pins(pin_path)?.contains(&(commit.to_string(), tree.to_string(), digest.to_string())) {
                return Err("reviewed compiler pin revoked during staging".into());
            }
            if unsafe { fchmod(sealed, 0o500) } != 0 { return Err("could not seal reviewed compiler".into()); }
            let seals = F_SEAL_WRITE | F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL;
            if unsafe { fcntl(sealed, F_ADD_SEALS, seals) } != 0 { return Err("could not seal reviewed compiler".into()); }
            if unsafe { fcntl(sealed, F_GET_SEALS) } & seals != seals { return Err("compiler memfd not fully sealed".into()); }
            if unsafe { lseek(sealed, 0, 0) } < 0 { return Err("could not seal reviewed compiler".into()); }
            std::mem::forget(src_file);
            Ok(sealed)
        })();
        if result.is_err() {
            unsafe { close(src); }
            if sealed >= 0 { unsafe { close(sealed); } }
        }
        result
    }
}

pub fn clean_compiler_env() -> BTreeMap<String, String> {
    let mut m = BTreeMap::new();
    m.insert("PATH".to_string(), "/usr/bin:/bin".to_string());
    m.insert("LANG".to_string(), "C".to_string());
    m.insert("LC_ALL".to_string(), "C".to_string());
    m.insert("TZ".to_string(), "UTC".to_string());
    m.insert("HOME".to_string(), "/nonexistent".to_string());
    m
}

#[allow(unused_variables)]
pub fn exec_staged_compiler(fd: i32, binary: &str, guest: &str) -> Result<(), String> {
    #[cfg(not(target_os = "linux"))]
    return Err("Linux sealed descriptor execution is unavailable".into());
    #[cfg(target_os = "linux")]
    {
    let argv: Vec<CString> = vec![CString::new(binary).unwrap(), CString::new(guest).unwrap()];
    let env: Vec<CString> = clean_compiler_env().into_iter()
        .map(|(k, v)| CString::new(format!("{k}={v}")).unwrap()).collect();
    let mut argv_ptrs: Vec<*const std::os::raw::c_char> = argv.iter().map(|s| s.as_ptr()).collect();
    argv_ptrs.push(std::ptr::null());
    let mut env_ptrs: Vec<*const std::os::raw::c_char> = env.iter().map(|s| s.as_ptr()).collect();
    env_ptrs.push(std::ptr::null());
    let empty = CString::new("").unwrap();
    let rc = unsafe { execveat(fd, empty.as_ptr(), argv_ptrs.as_ptr(), env_ptrs.as_ptr(), 0x1000 /*AT_EMPTY_PATH*/) };
    if rc != 0 { Err("execve on sealed descriptor failed".into()) } else { unreachable!() }
    }
}

fn main() -> ExitCode {
    let args: Vec<String> = env::args().collect();
    if args.len() != 6 {
        eprintln!("usage: sealed_compiler_launcher ABS_ELF SHA256 COMMIT TREE GUEST");
        return ExitCode::from(2);
    }
    match stage_compiler(&args[1], &args[2], &args[3], &args[4], &pins::default_pins_path()) {
        Ok(fd) => match exec_staged_compiler(fd, &args[1], &args[5]) {
            Ok(()) => unreachable!(),
            Err(e) => { eprintln!("ATTOXP_SEALED_COMPILER_DENIED: {e}"); ExitCode::from(3) }
        },
        Err(e) => { eprintln!("ATTOXP_SEALED_COMPILER_DENIED: {e}"); ExitCode::from(3) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::os::unix::fs::PermissionsExt;

    fn linux_and_cc() -> bool { Path::new("/proc/self/fd").exists() && Command::new("cc").arg("--version").output().is_ok() }

    struct Fixture { dir: PathBuf, binary: PathBuf, commit: String, tree: String, digest: String, list: PathBuf }
    impl Fixture {
        fn new() -> Self {
            static COUNTER: std::sync::atomic::AtomicU64 = std::sync::atomic::AtomicU64::new(0);
            let dir = env::temp_dir().join(format!("attoxp-sealed-{}-{}-{}", std::process::id(), COUNTER.fetch_add(1, std::sync::atomic::Ordering::SeqCst),
                std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos()));
            fs::create_dir_all(&dir).unwrap();
            let binary = dir.join("test-elf");
            Self::build(&binary, 42);
            let digest = pins::sha256_hex(&fs::read(&binary).unwrap());
            let f = Self { dir: dir.clone(), binary, commit: "a".repeat(40), tree: "b".repeat(40), digest, list: dir.join("reviewed.tsv") };
            f.enroll(&f.digest);
            f
        }
        fn build(path: &Path, value: i32) {
            let c = path.with_extension("c");
            fs::write(&c, format!("int main(void) {{ return {value}; }}\n")).unwrap();
            assert!(Command::new("cc").args(["-O2", &c.to_string_lossy(), "-o", &path.to_string_lossy()]).status().unwrap().success());
            fs::set_permissions(path, fs::Permissions::from_mode(0o500)).unwrap();
        }
        fn enroll(&self, digest: &str) {
            fs::write(&self.list, format!("{}\nllvm\t{}\t{}\t{}\n", pins::HEADER, self.commit, self.tree, digest)).unwrap();
        }
        fn stage(&self, binary: Option<&Path>, digest: Option<&str>, pin: Option<&Path>) -> Result<i32, String> {
            stage_compiler(&binary.unwrap_or(&self.binary).to_string_lossy(), digest.unwrap_or(&self.digest),
                           &self.commit, &self.tree, pin.unwrap_or(&self.list))
        }
    }
    impl Drop for Fixture { fn drop(&mut self) { let _ = fs::remove_dir_all(&self.dir); } }

    fn execute_descriptor(fd: i32, binary: &Path) -> i32 {
        let child = unsafe { fork() };
        if child == 0 {
            if exec_staged_compiler(fd, &binary.to_string_lossy(), "fixture.atto").is_err() { unsafe { _exit(127); } }
            unsafe { _exit(127); }
        }
        let mut status: i32 = 0;
        unsafe { waitpid(child, &mut status, 0); close(fd); }
        if status & 0x7f == 0 { (status >> 8) & 0xff } else { -1 }
    }

    #[test] fn executable_snapshot_runs_real_compiled_elf() {
        if !linux_and_cc() { return; }
        let f = Fixture::new();
        assert_eq!(execute_descriptor(f.stage(None, None, None).unwrap(), &f.binary), 42);
    }
    #[test] fn replacing_authorized_path_cannot_change_executed_binary() {
        if !linux_and_cc() { return; }
        let f = Fixture::new();
        let fd = f.stage(None, None, None).unwrap();
        let hostile = f.dir.join("hostile");
        Fixture::build(&hostile, 99);
        fs::rename(&hostile, &f.binary).unwrap();
        assert_eq!(execute_descriptor(fd, &f.binary), 42);
        assert!(f.stage(None, None, None).unwrap_err().contains("checksum mismatch"));
    }
    #[test] fn sealed_descriptor_rejects_overwrite() {
        if !linux_and_cc() { return; }
        let f = Fixture::new();
        let fd = f.stage(None, None, None).unwrap();
        let needed = F_SEAL_WRITE | F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL;
        assert_eq!(unsafe { fcntl(fd, F_GET_SEALS) } & needed, needed);
        assert_eq!(unsafe { write(fd, b"M".as_ptr() as *const std::ffi::c_void, 1) }, -1);
        unsafe { close(fd); }
    }
    #[test] fn wrong_hash_or_missing_reviewed_pin_fails() {
        if !linux_and_cc() { return; }
        let f = Fixture::new();
        assert!(f.stage(None, Some("f".repeat(64).as_str()), None).unwrap_err().contains("checksum mismatch"));
        fs::write(&f.list, format!("{}\n", pins::HEADER)).unwrap();
        assert!(f.stage(None, None, None).unwrap_err().contains("not in reviewed"));
    }
    #[test] fn non_elf_script_rejected_even_with_test_pin() {
        if !linux_and_cc() { return; }
        let f = Fixture::new();
        let script = f.dir.join("script");
        fs::write(&script, b"#!/bin/sh\nexit 42\n").unwrap();
        fs::set_permissions(&script, fs::Permissions::from_mode(0o500)).unwrap();
        let digest = pins::sha256_hex(b"#!/bin/sh\nexit 42\n");
        f.enroll(&digest);
        assert!(f.stage(Some(&script), Some(&digest), None).unwrap_err().contains("not a native ELF"));
    }
    #[test] fn compiler_environment_is_strict_allowlist() {
        let mut expected = BTreeMap::new();
        expected.insert("PATH".to_string(), "/usr/bin:/bin".to_string());
        expected.insert("LANG".to_string(), "C".to_string());
        expected.insert("LC_ALL".to_string(), "C".to_string());
        expected.insert("TZ".to_string(), "UTC".to_string());
        expected.insert("HOME".to_string(), "/nonexistent".to_string());
        assert_eq!(clean_compiler_env(), expected);
    }
    #[test] fn dynamic_loader_injection_cannot_reach_executed_elf() {
        if !linux_and_cc() { return; }
        let f = Fixture::new();
        Fixture::build(&f.binary, 42);
        let c = f.binary.with_extension("c");
        fs::write(&c, r#"
#include <stdlib.h>
#include <string.h>
int main(void) {
    if (getenv("LD_PRELOAD") || getenv("LD_AUDIT") ||
        getenv("LD_LIBRARY_PATH") || getenv("CPATH") ||
        getenv("GCC_EXEC_PREFIX") || getenv("COMPILER_PATH") ||
        getenv("PYTHONPATH") || getenv("ATTOXP_TEST_INJECTION"))
        return 91;
    if (!getenv("LC_ALL") || strcmp(getenv("LC_ALL"), "C") != 0)
        return 92;
    return 42;
}
"#).unwrap();
        assert!(Command::new("cc").args(["-O2", &c.to_string_lossy(), "-o", &f.binary.to_string_lossy()]).status().unwrap().success());
        fs::set_permissions(&f.binary, fs::Permissions::from_mode(0o500)).unwrap();
        let digest = pins::sha256_hex(&fs::read(&f.binary).unwrap());
        f.enroll(&digest);
        for key in ["LD_PRELOAD", "LD_AUDIT", "LD_LIBRARY_PATH", "CPATH", "GCC_EXEC_PREFIX", "COMPILER_PATH", "PYTHONPATH", "ATTOXP_TEST_INJECTION"] {
            env::set_var(key, "/tmp/does-not-exist");
        }
        let fd = f.stage(None, Some(&digest), None).unwrap();
        assert_eq!(execute_descriptor(fd, &f.binary), 42);
    }
    #[test] fn symlink_and_group_writable_path_denied() {
        if !linux_and_cc() { return; }
        let f = Fixture::new();
        let link = f.dir.join("symlink");
        std::os::unix::fs::symlink(&f.binary, &link).unwrap();
        assert!(f.stage(Some(&link), None, None).unwrap_err().contains("non-symlink"));
        fs::set_permissions(&f.binary, fs::Permissions::from_mode(0o770)).unwrap();
        assert!(f.stage(None, None, None).unwrap_err().contains("insecure"));
    }
}
