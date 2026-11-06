#!/usr/bin/env python3
"""Test sealed actual ELF execution, including pathname replacement race.

A tiny self-authored C program stands in for the compiler ONLY in a temporary
unit-test pin list. It is never enrolled in production compiler pins.
"""
import fcntl
import hashlib
import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

SRC = Path(__file__).resolve().parents[1] / "ci"
import sys
sys.path.insert(0, str(SRC))
import sealed_compiler_launcher as launch
import verify_approved_compiler as pins

class SealedCompilerTests(unittest.TestCase):
    def setUp(self):
        if not os.path.exists("/proc/self/fd") or not shutil.which("cc"):
            self.skipTest("requires Linux fd-exec and C compiler")
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.binary = self.root / "test-elf"
        self.build(self.binary, 42)
        self.commit, self.tree = "a" * 40, "b" * 40
        self.digest = hashlib.sha256(self.binary.read_bytes()).hexdigest()
        self.list = self.root / "reviewed.tsv"
        self.list.write_text(pins.HEADER + "\n" +
            f"llvm\t{self.commit}\t{self.tree}\t{self.digest}\n")

    def build(self, path, value):
        c = path.with_suffix(".c")
        c.write_text(f"int main(void) {{ return {value}; }}\n")
        subprocess.run(["cc", "-O2", str(c), "-o", str(path)],
                       check=True, capture_output=True)
        path.chmod(0o500)

    def stage(self, binary=None, digest=None, pin=None):
        return launch.stage_compiler(
            str(self.binary if binary is None else binary),
            self.digest if digest is None else digest,
            self.commit, self.tree, self.list if pin is None else pin)

    def execute_descriptor(self, fd):
        child = os.fork()
        if child == 0:
            try:
                os.execve(fd, [str(self.binary)], dict(os.environ))
            except Exception:
                os._exit(127)
        _, status = os.waitpid(child, 0)
        os.close(fd)
        return os.waitstatus_to_exitcode(status)

    def test_executable_snapshot_runs_real_compiled_elf(self):
        self.assertEqual(self.execute_descriptor(self.stage()), 42)

    def test_replacing_authorized_path_cannot_change_executed_binary(self):
        fd = self.stage()
        hostile = self.root / "hostile"
        self.build(hostile, 99)
        os.replace(hostile, self.binary)
        self.assertEqual(self.execute_descriptor(fd), 42)
        with self.assertRaisesRegex(pins.AdmissionError, "checksum mismatch"):
            self.stage()

    def test_sealed_descriptor_rejects_overwrite(self):
        fd = self.stage()
        try:
            needed = (fcntl.F_SEAL_WRITE | fcntl.F_SEAL_GROW |
                      fcntl.F_SEAL_SHRINK | fcntl.F_SEAL_SEAL)
            self.assertEqual(fcntl.fcntl(fd, fcntl.F_GET_SEALS) & needed, needed)
            with self.assertRaises(OSError):
                os.write(fd, b"M")
        finally:
            os.close(fd)

    def test_wrong_hash_or_missing_reviewed_pin_fails(self):
        with self.assertRaisesRegex(pins.AdmissionError, "checksum mismatch"):
            self.stage(digest="f" * 64)
        self.list.write_text(pins.HEADER + "\n")
        with self.assertRaisesRegex(pins.AdmissionError, "not in reviewed"):
            self.stage()

    def test_non_elf_script_rejected_even_with_test_pin(self):
        script = self.root / "script"
        script.write_bytes(b"#!/bin/sh\nexit 42\n")
        script.chmod(0o500)
        digest = hashlib.sha256(script.read_bytes()).hexdigest()
        self.list.write_text(pins.HEADER + "\n" +
            f"llvm\t{self.commit}\t{self.tree}\t{digest}\n")
        with self.assertRaisesRegex(pins.AdmissionError, "not a native ELF"):
            self.stage(binary=script,digest=digest)

    def test_symlink_and_group_writable_path_denied(self):
        link = self.root / "symlink"
        link.symlink_to(self.binary)
        with self.assertRaisesRegex(pins.AdmissionError, "non-symlink"):
            self.stage(binary=link)
        self.binary.chmod(0o770)
        with self.assertRaisesRegex(pins.AdmissionError, "insecure"):
            self.stage()

if __name__ == "__main__":
    test = unittest.main(exit=False, verbosity=2)
    if not test.result.wasSuccessful():
        raise SystemExit(1)
    print("ATTOXP_COMPILER_SEALED_FD_EXECUTION_HOST_ONLY_PASS")
