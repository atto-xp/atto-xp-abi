# AttoXP native counter M1 executable vertical slice

Run `make test`, `make asan` and `make demo` in this repository.

This links the real C ABI `axp_ui_submit_v1` symbol and an independent
host-only, bounded `axp_host_*_v1` engine into an actual native executable.
A counter transaction `ADD 40; ADD 2` produces exactly `42`.
The same process tests rejected forged owner, stale generation, missing actor
grant, wrong thread, malformed final operation (rollback), quota exceed,
request replay, closed scene and nonreused scene identity.

Wire protocol is **five bytes per operation**:
1 byte opcode (1=ADD, 2=SET, 3=RESET), 4 little-endian bytes encoding a
signed int32 value. No op executes until the full transaction validates.
Valid counter range is [-1000000,1000000]. Revision increments once per
successful full transaction. Request IDs are strictly increasing per scene.

The bare `axp_ui_submit_v1` is a *linked, fail-closed entrypoint* that
returns `AXP_UI_DENIED_CAPABILITY` because it has no authenticated host
context. The working authenticated path is `axp_host_apply_v1`.
Only a native runtime may create the `axp_host_actor_v1` context. It is not
a guest-writable authorization token; an OS UI adapter must obtain actor
identity and capabilities from trusted runtime state and recheck permissions.

The engine captures the creating pthread as UI thread, generates a random
128-bit scene identity from the OS, and disallows scene ID reuse for its
lifetime. It does not draw UIKit or Android views, asynchronously dispatch
operations, or execute a compiled AttoLang guest. That separate work remains
to be implemented. The executable proves actual native C linking and host
transaction semantics rather than just header syntax.

## Authorization-before-buffer-read hardening

The native transaction engine now validates actor ownership, scene lifetime,
handle generation, capability, revision and replay identity **before it reads
any command bytes**. A regression test passes a deliberately unreadable
pointer with a wrong actor and requires a denied-owner result instead of
memory access. Authenticated callers must still pass a valid readable buffer;
production FFI must copy bytes from a safe guest memory accessor (this C
library alone cannot validate arbitrary native pointers).
