# LLVM native-codegen parity gate

`make llvm-ir-roundtrip` emits LLVM IR from the actual production C counter
engine via Clang, recompiles the IR into an object, statically links it with
the independent C ABI entry and native counter tests, and requires stdout
`42`. This exercises LLVM's native code generator for the real C host engine
and repeats failure/rollback/ownership negatives against the recompiled code.

`make llvm-bridge` separately compiles an authored LLVM IR entrypoint
calling `axp_counter_42_v1`, proving ABI link/execute from LLVM IR.

**Neither test compiles AttoLang `.atto` guest code.** The canonical
AttoLang LLVM compiler test implementation is proposed in
`ores-truffle-oreslang/oreslang-source.llvm#1368`. Its hosted CI
currently has zero-step failures, so it is NOT_EXECUTED and must not be
counted as verified guest compiler parity.

No private compiler source is copied to this repository. The LLVM IR
round-trip is fully runnable here with Clang.
