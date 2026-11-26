#!/usr/bin/env bash
# Host CI negative controls. Never claim this is an official compiler guest run.
set -euo pipefail
export LC_ALL=C
cd "$(/usr/bin/dirname "$0")/.."
work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT
clang_path="$(readlink -f "$(command -v clang)")"
objcopy_path="$(readlink -f "$(command -v objcopy)")"
cat >"$work/fake.c" <<'C'
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  FILE *f = fopen(argv[1], "rb");
  if (!f) return 2;
  char source[4096] = {0};
  (void)fread(source, 1, sizeof source - 1, f);
  (void)fclose(f);
#if SOURCE_SENSITIVE
  if (strstr(source, "return 40 + 1;"))
    puts("define i32 @main() { ret i32 41 }");
  else
    puts("define i32 @main() { ret i32 42 }");
#else
  puts("define i32 @main() { ret i32 42 }");
#endif
  return 0;
}
C
run_control() {
  local mode="$1" exit_expected="$2" witness="$3" status=0
  clang -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
    -DSOURCE_SENSITIVE="$mode" "$work/fake.c" -o "$work/fake"
  chmod 0500 "$work/fake"
  ATTOXP_ATTO_LLVM_COMPILER="$work/fake" \
  ATTOXP_ATTO_LLVM_SHA256="$(sha256sum "$work/fake" | cut -d' ' -f1)" \
  ATTOXP_CLANG="$clang_path" \
  ATTOXP_CLANG_SHA256="$(sha256sum "$clang_path" | cut -d' ' -f1)" \
  ATTOXP_OBJCOPY="$objcopy_path" \
  ATTOXP_OBJCOPY_SHA256="$(sha256sum "$objcopy_path" | cut -d' ' -f1)" \
  ATTOXP_EXPECTED_HEAD="$(git rev-parse HEAD)" \
  ATTOXP_EXPECTED_TREE="$(git rev-parse HEAD^{tree})" \
    bash ci/atto_guest_metamorphic.sh >"$work/result.log" 2>&1 || status=$?
  cat "$work/result.log"
  /usr/bin/test "$status" -eq "$exit_expected"
  /usr/bin/grep -Fq "$witness" "$work/result.log"
  if /usr/bin/grep -Fq 'ATTOXP_GUEST_DIFFERENTIAL_NATIVE_ABI_EXECUTED' \
      "$work/result.log"; then
    echo 'FALSE_GUEST_SUCCESS_MARKER' >&2
    exit 1
  fi
}
# The constant-IR fake passes only the first source, then must be caught.
run_control 0 31 ATTOXP_GUEST_METAMORPHIC_MISMATCH
echo 'ATTOXP_CONSTANT_ELF_COMPILER_REJECTED=PASS'
# The two-value fake passes both positive sources, but accepts unbound names.
run_control 1 32 ATTOXP_GUEST_NEGATIVE_SOURCE_ACCEPTED
echo 'ATTOXP_INVALID_SOURCE_ELF_COMPILER_REJECTED=PASS'
