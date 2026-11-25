# Authorized AttoLang compiler → native AttoXP ABI acceptance

**Do not confuse negative compiler controls with official guest execution.**
The ordinary PR workflow builds two **fake native ELF** compilers to prove
the admission script rejects (1) canned LLVM IR returning 42 regardless
of source and (2) a compiler that handles distinct 42/41 positives while
accepting a malformed reference to an undefined name. These runs establish
only that the admission suite can detect two specific false-positive classes.

## The actual compiler acceptance gate

An administrator must provision an independently approved native LLVM
compiler binary on a private Linux runner tagged \`atto-compiler-authorized\`,
and an environment \`atto-xp-compiler-approval\` with independent approvers.
Configure these environment variables with reviewed path and digest pairs:

- \`ATTOXP_ATTO_LLVM_COMPILER\`, \`ATTOXP_ATTO_LLVM_SHA256\`
- \`ATTOXP_CLANG\`, \`ATTOXP_CLANG_SHA256\`
- \`ATTOXP_OBJCOPY\`, \`ATTOXP_OBJCOPY_SHA256\`

No workflow downloads private compiler source from another organization, no
cross-org token is used and no private-source mirror is created.

\`ci/atto_guest_metamorphic.sh\` requires exact source HEAD/tree and a clean
tracked Git worktree. All tools are absolute, executable, nonsymlink paths
checked against their SHA256 digests. The compiler must be an ELF binary,
is staged in a temporary private directory and is rehashed before use.

The verified committed \`tests/atto_guest_value.atto\` source must compile
and link as a real LLVM guest to the trusted local AttoXP C counter ABI
with process exit 42. A one-expression mutation of that same .atto
source must compile and link to a distinct process exit 41. A third
mutation referencing an unbound guest symbol must **fail compilation**
and leave no IR artifact. Both positives run actual
\`native/counter_engine.c\`, \`native/atto_guest_value_bridge.c\`
and \`native/atto_guest_driver.c\`, with no guest-created actor authority.

The script prints source head/tree, approved compiler digest, hashes of
the .atto sources, compiler-produced LLVM IR, LLVM guest objects and
native linked executables. The authorized GitHub job logs run ID, attempt,
tool identity and captures a non-promoting output artifact.

### Proof ceiling and missing preconditions

An ELF header and reviewed SHA256 pin are not an attestation that the
compiler binary was built from a specific private source commit. An
independently reviewed source-to-binary signed builder attestation is a
separate prerequisite for **compiler provenance** assurance.

The successful candidate establishes only compiler-binary-pinned scalar
AttoLang guest execution through this repository's actual local native
C counter ABI. It does **not** execute \`atto-xp-runtime\` UI event
queues, UIKit, Android Views, AppKit, GTK, Win32 or cross-backend guest
parity. None of those may be marked complete from this run.

The authorized workflow is intentionally \`workflow_dispatch\` on a
protected private runner/environment. Without such a runner and reviewed
approved binary, the guest lane remains **NOT_EXECUTED**. A zero-step
workflow run indicates runner admission failure rather than compile or
test success; negative fake-compiler controls cannot promote guest proof.
The workflow must exist on the repository default branch for standard
manual dispatch availability. Do not prematurely merge an unreviewed PR
just to enable the manual workflow.
