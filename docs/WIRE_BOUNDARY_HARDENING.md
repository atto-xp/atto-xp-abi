# Native ABI wire cursor and writer bounds

The public wire cursor previously calculated `size - offset` without checking
`offset > size`. An invalid cursor could underflow that subtraction and
perform pointer arithmetic beyond the supplied buffer. Malformed cursor structs
now return -1 before pointer arithmetic; NULL operation pointers and nonempty
NULL buffers also fail closed.

The writer previously computed `capacity - size` before checking whether
`size > capacity`, another unsigned underflow. We now poison invalid writers
without writing. Nonempty NULL UTF-8 strings are rejected without dereference.

`tests/wire_boundary_hardening_test.c` runs against **real native C source**
under ASan/UBSan. The CI job mutates the production C cursor guard in a
temporary copy, compiles the mutant, and requires the named fail-open witness
with status 91. This check is independent of active ABI PR #8/#9/#10.

**Evidence:** native-host source only. Not compiler-generated AttoLang guest,
OS-device parity, an unbounded proof, or code signing. Verify immutable PR
head/tree, run attempt and nonzero job steps before treating as executed.
