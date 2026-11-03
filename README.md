# AttoXP ABI

Versioned, C-compatible host boundary for AttoLang (`.atto`) native UI applications.

**Current status: source-only M0 seed — NOT_IMPLEMENTED.** This repository does not currently provide a native UI library, linked ABI, simulator build or device proof.

## Scope

- Define the native UI ABI major/minor negotiation and numeric status codes.
- Specify opaque handle identity, generation fencing, ownership and lifecycle.
- Admit bounded, data-only UI transactions; never send native pointers or closures through actor channels.
- Require explicit memory ownership and exception-safe error conversion at each FFI boundary.

## Initial source

`src/abi_v1.atto` is a pure, fail-closed policy oracle for ABI version and batch-limit checks. It is **not** the native handle table, ABI implementation, or an authorization gate.

## Security and evidence

Native adapters must independently check app, scene, actor, handle kind, generation and lifecycle before dereferencing a view, and again after asynchronous dispatch. Reject incompatible ABI major versions. No panic or exception may cross the C boundary.

Track [AttoXP M0 security issue #329](https://github.com/ores-truffle-oreslang/oreslang-platform-conformance/issues/329) and [draft ABI/conformance PR #330](https://github.com/ores-truffle-oreslang/oreslang-platform-conformance/pull/330). Those resources are design context, not evidence that the implementation exists. Cross-organization source transfers require separate approval.

### First acceptance milestone

Specify and independently review a native C header, implement a generation-fenced handle table, run sanitizers and fail-closed negatives, and obtain exact-head stepful receipts before advertising ABI-link support.
