# AttoXP ABI — working native counter vertical slice

**Also here:** the guest ABI and scene wire format that real `.atto` apps run on. See `include/attoxp_guest_abi_v1.h` and `include/attoxp_wire_v1.h`; `make test` and `make asan` cover them.


This repository now builds a **real C11 static native library** and links a
counter executable using the AttoXP native ABI. It executes an atomic counter
transaction `ADD 40; ADD 2` and prints **`42`**.

```sh
make test   # build library, link executable, assert stdout 42 and negative cases
make asan   # rerun with AddressSanitizer and UndefinedBehaviorSanitizer
make demo   # execute the native counter demo
```

The library exports `axp_host_init_v1`, `axp_host_open_v1`,
`axp_host_apply_v1`, `axp_host_read_v1`, `axp_host_close_v1`,
`axp_host_destroy_v1`, and a deliberately fail-closed
`axp_ui_submit_v1` when no trusted caller context is provided.

The working path is **native C**, with a 128-bit OS-generated handle,
scene/actor fencing, explicit runtime capability, UI-thread enforcement,
bounded little-endian transactions, replay/revision checks, atomic failure,
and non-reusable scene identities. See
[the native-counter implementation and test contract](docs/NATIVE_COUNTER_EXECUTABLE.md).

`src/abi_v1.atto` and `src/abi_preflight.atto` are AttoLang
source-level policies; **they have not been compiled as guests**.
This is not yet UIKit/Android rendering, a mobile simulator run, or a
production-ready AttoLang-to-C ABI bridge.

Next: bind the actual AttoLang compiler and platform adapters to the tested
ABI with an authenticated actor context and execute the same fixture on
iOS and Android. See
[AttoXP issue #329](https://github.com/ores-truffle-oreslang/oreslang-platform-conformance/issues/329).
