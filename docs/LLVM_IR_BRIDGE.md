# Executable LLVM IR to native C ABI bridge

`make llvm-bridge` compiles `tests/llvm_counter_entry.ll` with Clang's LLVM
IR frontend, statically links `libattoxp_counter.a`, calls
`axp_counter_42_v1()` in native C, and requires executable exit status **42**.

This is a genuine linked executable crossing an LLVM IR / C ABI boundary.
The C host creates a random opaque scene, checks a trusted actor, applies a
bounded two-command atomic transaction and closes the scene. Any failure
returns code 125 instead of 42.

**Important:** The `.ll` file is handwritten and does not come from the
AttoLang compiler. It does *not* prove `.atto` LLVM frontend parity.
For that distinct compiler→IR→Clang→guest pipeline, see
https://github.com/ores-truffle-oreslang/oreslang-source.llvm/pull/1353.
Also neither stage runs an iOS/Android native UI app.
