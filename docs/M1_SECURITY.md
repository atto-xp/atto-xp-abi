# ABI v1 M1 audit

The original `src/abi_v1.atto` has pure predicates; it is not a native ABI. This
branch adds a separately compiled C11 header with frozen field sizes and numeric
errors, a host-shape test, and an additional `.atto` preflight oracle.

The inline C checks reject malformed **shapes**, not ownership or untrusted UI
operations. Production must bind unpredictable 128-bit host-created identities
to app/scene/actor, generation, kind and lifecycle in the native handle table,
copy and fully validate the entire batch, enforce UI-thread-only mutations,
and catch all exceptions before crossing the C ABI.

`make test` is HOST-ONLY. The external `axp_ui_submit_v1` symbol is
intentionally unimplemented and unlinked. No native adapter, compiler-backed
`.atto` execution, simulator or device support is claimed.
