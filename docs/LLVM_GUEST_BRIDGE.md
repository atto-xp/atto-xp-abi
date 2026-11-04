# Compiler-produced AttoLang guest → trusted native AttoXP ABI

## What this slice proves

The source `tests/atto_guest_value.atto` returns 42 from an actual AttoLang `main`.
The guarded runner `ci/atto_guest_bridge.sh` asks an independently provisioned,
SHA-256-pinned `oreslang-llvmc` to emit LLVM IR, compiles that IR using pinned
Clang, and renames the **compiled** ELF `main` symbol to
`attoxp_guest_main` using pinned objcopy. It does not fabricate a guest LLVM
body or substitute the handwritten `tests/llvm_counter_entry.ll`.

The C driver calls the guest to obtain the scalar 42, then the trusted native
adapter `axp_guest_value_to_counter_v1` opens its own actor-owned scene,
submits the encoded ADD operation, verifies revision 1 and counter 42,
closes the scene, and destroys the host. The guest never receives owner
credentials, capability flags, opaque native tokens, or an FFI callback.

This is a **Linux native ABI-link guest slice**, not UIKit/Android rendering,
a general AttoLang FFI implementation, sandbox isolation, or simulator/device
evidence. The native bridge is intentionally a narrow proof, not an actor
message transporting closures or pointers.

## Provenance admission — no source mirroring

Only run on an approved CI runner that already contains a trusted compiler.
Private compiler or proxy repositories must not be mirrored into this repo
or a foreign organization merely to obtain Actions capacity.

Required environment variables, with **absolute, executable non-symlink
paths** and lowercase SHA-256 digests:

- `ATTOXP_ATTO_LLVM_COMPILER` / `ATTOXP_ATTO_LLVM_SHA256`
- `ATTOXP_CLANG` / `ATTOXP_CLANG_SHA256`
- `ATTOXP_OBJCOPY` / `ATTOXP_OBJCOPY_SHA256`
- `ATTOXP_EXPECTED_HEAD` / `ATTOXP_EXPECTED_TREE`

Run `make guest-bridge` only after independently verifying the source
organization, compiler ownership and full runtime dependency provenance. The
script checks exact Git commit/tree, clean tracked changes, and the three
binary digests. The output has the form
`ATTOXP_ATTO_LLVM_GUEST_TO_NATIVE_ABI=PASS head=... tree=... source_sha256=...`.

The file-hash checks do **not** attest dynamic libraries, the operating-system
loader, runner group restrictions, or independent review. An acceptable
release receipt must separately bind runner/job/attempt, step list, compiler
dependencies, toolchain manifest, fixture hash, artifact hash, target, and
independent review. Never infer that a run with `steps=[]` succeeded.

## Available validation and release boundary

`make test` executes the native C counter and host-only scalar bridge, with
`-UNDEBUG` to retain security assertions. `make asan` exercises these under
ASan/UBSan. CI also verifies `ci/atto_guest_bridge.sh` refuses execution
without an approved compiler. None of those host-only results proves that
`tests/atto_guest_value.atto` was compiled.

Once an authorized, pinned LLVM compiler exists, run the script and check a
stepful exact-head job. Only then advance the evidence class to
compiler-produced guest → native C ABI; separately implement renderer,
scene lifecycle, and platform device receipts.
