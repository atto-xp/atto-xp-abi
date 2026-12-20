# Header Invariants

Structural invariants of the public C headers in `include/`, enforced by
[`tools/abi_header_guard.rs`](../tools/abi_header_guard.rs).

## Evidence class

`STRUCTURAL_ONLY`. The guard reads header text; it does not preprocess,
compile or link. It proves nothing about C correctness, symbol visibility or
cross-language ABI layout. `extern "C"` and macro presence are checked
textually, so a macro inside a comment could in principle satisfy them.

## Invariants

1. **Include guard shape.** For a header `foo.h`, line 1 is
   `#ifndef FOO_H`, line 2 is `#define FOO_H` (upper-snake of the file name),
   and the last line is `#endif`.
2. **Versioned headers carry a version macro.** Every `*_v1.h` defines at
   least one macro whose name contains `V1`. Today the include guard itself
   satisfies this; a header that removes both its guard `V1` and any other
   `V1` macro fails.
3. **MAJOR/MINOR pairing.** Every `*_MAJOR` macro defined in a header has a
   paired `*_MINOR` macro in the same header.
4. **Spec table is closed.** `tools/abi_header_guard.rs` carries a
   per-file `SPECS` table. A header in `include/` without a spec entry fails,
   and a spec entry whose file is missing fails. Adding a public header is
   therefore an explicit, reviewed decision.
5. **`extern "C"` matches the spec in both directions.** A header that gains
   or loses `extern "C"` fails until the spec is updated. Known exceptions
   recorded in the spec table:
   - `attoxp_counter_engine_v1.h` — no `extern "C"` (tracked as an issue).
   - `attoxp_wire_v1.h` — has `extern "C"` but no version macros of its own.
6. **Text hygiene.** Valid UTF-8, no BOM, no CRLF, no tabs, no trailing
   whitespace, exactly one final newline, non-empty.

## Current spec table

| Header | `extern "C"` | Required version macros |
| --- | --- | --- |
| `attoxp_counter_engine_v1.h` | no | — |
| `attoxp_guest_abi_v1.h` | yes | `AXP_GUEST_ABI_MAJOR`, `AXP_GUEST_ABI_MINOR` |
| `attoxp_ui_abi_v1.h` | yes | `ATTOXP_UI_MAJOR`, `ATTOXP_UI_MINOR` |
| `attoxp_wire_v1.h` | yes | — |

## Running it

From the repository root:

```sh
rustc --edition=2021 -D warnings --test tools/abi_header_guard.rs -o t && ./t
rustc --edition=2021 -D warnings tools/abi_header_guard.rs -o guard && ./guard --all
```

The unit-test binary reads `include/` relative to the working directory, so
run it from the repository root (as
[`.github/workflows/abi-header-guard.yml`](../.github/workflows/abi-header-guard.yml)
does).
