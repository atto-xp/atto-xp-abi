#!/usr/bin/env bash
# Native AttoXP ABI with actual source-differential compiler output. A successful
# run is a C-host guest candidate, NOT a signed compiler or UI/device proof.
set -euo pipefail
export LC_ALL=C
cd "$(/usr/bin/dirname "$0")/.."

: "${ATTOXP_ATTO_LLVM_COMPILER:?approved compiler binary path required}"
: "${ATTOXP_ATTO_LLVM_SHA256:?approved compiler SHA-256 required}"
: "${ATTOXP_CLANG:?approved clang path required}"
: "${ATTOXP_CLANG_SHA256:?approved clang SHA-256 required}"
: "${ATTOXP_OBJCOPY:?approved objcopy path required}"
: "${ATTOXP_OBJCOPY_SHA256:?approved objcopy SHA-256 required}"
: "${ATTOXP_EXPECTED_HEAD:?exact source HEAD required}"
: "${ATTOXP_EXPECTED_TREE:?exact source tree required}"

[[ "$(uname -s)" = Linux ]]
[[ "$ATTOXP_EXPECTED_HEAD" =~ ^[0-9a-f]{40}$ &&
   "$ATTOXP_EXPECTED_TREE" =~ ^[0-9a-f]{40}$ ]]
/usr/bin/test "$(/usr/bin/git rev-parse HEAD)" = "$ATTOXP_EXPECTED_HEAD"
/usr/bin/test "$(/usr/bin/git rev-parse 'HEAD^{tree}')" = "$ATTOXP_EXPECTED_TREE"
/usr/bin/git diff --quiet --
/usr/bin/git diff --cached --quiet --
check_tool() {
  local path="$1" digest="$2" name="$3"
  [[ "$path" = /* && -f "$path" && -x "$path" && ! -L "$path" &&
     "$digest" =~ ^[0-9a-f]{64}$ ]] ||
     { printf 'INVALID_APPROVED_TOOL=%s\n' "$name" >&2; exit 2; }
  printf '%s  %s\n' "$digest" "$path" | /usr/bin/sha256sum -c - >&2
}
check_tool "$ATTOXP_ATTO_LLVM_COMPILER" "$ATTOXP_ATTO_LLVM_SHA256" compiler
check_tool "$ATTOXP_CLANG" "$ATTOXP_CLANG_SHA256" clang
check_tool "$ATTOXP_OBJCOPY" "$ATTOXP_OBJCOPY_SHA256" objcopy
# Do not accept an approved-hash shell wrapper as an LLVM compiler.
magic="$(/usr/bin/od -An -tx1 -N4 "$ATTOXP_ATTO_LLVM_COMPILER" |
         /usr/bin/tr -d ' \n')"
[[ "$magic" = 7f454c46 ]] ||
  { echo 'ATTOXP_GUEST_NON_ELF_COMPILER_REJECTED' >&2; exit 2; }

work="$(/usr/bin/mktemp -d)"
trap '/usr/bin/rm -rf -- "$work"' EXIT
# Stage binary bytes and rehash immediately before execution, closing a
# straightforward hash-then-execute swap at the operator-supplied path.
install -m 0500 "$ATTOXP_ATTO_LLVM_COMPILER" "$work/approved-compiler"
printf '%s  %s\n' "$ATTOXP_ATTO_LLVM_SHA256" "$work/approved-compiler" |
  /usr/bin/sha256sum -c - >&2
compiler="$work/approved-compiler"
source42=tests/atto_guest_value.atto
/usr/bin/test -s "$source42"
[[ "$(/usr/bin/grep -oF 'return 40 + 2;' "$source42" | /usr/bin/wc -l)" -eq 1 ]] ||
  { echo 'ATTOXP_SOURCE_FIXTURE_DRIFT' >&2; exit 2; }
/usr/bin/sed 's/return 40 + 2;/return 40 + 1;/' "$source42" > "$work/guest41.atto"
/usr/bin/sed 's/return 40 + 2;/return unbound_guest_symbol + 2;/' \
  "$source42" > "$work/guest_bad.atto"

compile_and_execute() {
  local name="$1" source="$2" expected="$3" status=0
  "$compiler" "$source" >"$work/$name.ll" 2>"$work/$name.compiler.stderr" ||
    { printf 'ATTOXP_VALID_SOURCE_REJECTED=%s\n' "$name" >&2; exit 20; }
  /usr/bin/test -s "$work/$name.ll"
  "$ATTOXP_CLANG" -Werror -Wno-override-module -x ir -c \
    "$work/$name.ll" -o "$work/$name.raw.o"
  "$ATTOXP_OBJCOPY" --redefine-sym main=attoxp_guest_main \
    "$work/$name.raw.o" "$work/$name.guest.o"
  /usr/bin/nm -g "$work/$name.guest.o" |
    /usr/bin/grep -Eq ' [TW] attoxp_guest_main$'
  "$ATTOXP_CLANG" -std=c11 -O2 -Wall -Wextra -Werror -pedantic -pthread \
    native/counter_engine.c native/atto_guest_value_bridge.c \
    native/atto_guest_driver.c "$work/$name.guest.o" -o "$work/$name.exe"
  "$work/$name.exe" >"$work/$name.stdout" 2>"$work/$name.stderr" || status=$?
  /usr/bin/test ! -s "$work/$name.stdout"
  /usr/bin/test ! -s "$work/$name.stderr"
  if [[ "$status" -ne "$expected" ]]; then
    printf 'ATTOXP_GUEST_METAMORPHIC_MISMATCH case=%s expected=%s actual=%s\n' \
      "$name" "$expected" "$status" >&2
    exit 31
  fi
}
compile_and_execute guest42 "$source42" 42
compile_and_execute guest41 "$work/guest41.atto" 41
# A fake compiler that maps two known sources to correct IR yet accepts all
# invalid programs must fail. Never treat a nonzero compiler exit with leftover
# usable IR as clean rejection.
if "$compiler" "$work/guest_bad.atto" >"$work/bad.ll" 2>"$work/bad.stderr"; then
  echo 'ATTOXP_GUEST_NEGATIVE_SOURCE_ACCEPTED' >&2
  exit 32
fi
if /usr/bin/test -s "$work/bad.ll"; then
  echo 'ATTOXP_GUEST_FAILED_COMPILATION_EMITTED_IR' >&2
  exit 33
fi

printf 'ATTOXP_GUEST_DIFFERENTIAL_NATIVE_ABI_EXECUTED head=%s tree=%s\n' \
  "$ATTOXP_EXPECTED_HEAD" "$ATTOXP_EXPECTED_TREE"
printf 'COMPILER_BINARY_SHA256=%s\n' "$ATTOXP_ATTO_LLVM_SHA256"
for f in "$source42" "$work/guest41.atto" \
         "$work/guest42.ll" "$work/guest41.ll" \
         "$work/guest42.guest.o" "$work/guest41.guest.o" \
         "$work/guest42.exe" "$work/guest41.exe"; do
  /usr/bin/sha256sum "$f"
done
echo 'EVIDENCE_CLASS=COMPILER_BINARY_PINNED_NATIVE_ABI_REVIEW_REQUIRED'
echo 'NATIVE_UI_EFFECT=NOT_EXECUTED'
echo 'CROSS_BACKEND_GUEST_PARITY=NOT_EXECUTED'
