#!/usr/bin/env bash
# Compile real native implementation and require executable counterexamples.
set -euo pipefail
root="$(pwd -P)"
test -f "$root/native/attoxp_wire.c"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/native" "$root/evidence/formal"
cp -R "$root/include" "$work/include"
source="$root/native/attoxp_wire.c"
original="$(sha256sum "$source" | cut -d' ' -f1)"
{
  printf 'source_head=%s\n' "$(git rev-parse HEAD)"
  printf 'source_tree=%s\n' "$(git rev-parse HEAD^{tree})"
  printf 'native_wire_sha256=%s\n' "$original"
} > "$root/evidence/formal/wire-provenance.txt"
cc -std=c11 -O1 -Wall -Wextra -Werror -pedantic -UNDEBUG \
  "$source" "$root/tests/formal_wire_refinement_test.c" -o "$work/baseline"
"$work/baseline" > "$root/evidence/formal/wire-baseline.log"
grep -Fq 'WIRE_HOST_REFINEMENT_PASS' "$root/evidence/formal/wire-baseline.log"
mutant() {
  local name="$1" old="$2" new="$3"
  ORIGINAL="$source" DEST="$work/native/attoxp_wire.c" OLD="$old" NEW="$new" \
    python3 - <<'PY'
import os
s=open(os.environ["ORIGINAL"],encoding="utf8").read()
old=os.environ["OLD"]
if s.count(old)!=1:
    raise SystemExit("Reviewed production guard absent or nonunique")
open(os.environ["DEST"],"w",encoding="utf8").write(
    s.replace(old,os.environ["NEW"]))
PY
  cc -std=c11 -O1 -Wall -Wextra -Werror -pedantic -UNDEBUG \
    "$work/native/attoxp_wire.c" "$root/tests/formal_wire_refinement_test.c" \
    -o "$work/$name" > "$work/$name.compiler" 2>&1 || {
      echo "Compiler failure is not mutation evidence for $name" >&2
      cat "$work/$name.compiler" >&2
      return 1
    }
  if "$work/$name" > "$root/evidence/formal/wire-$name.log" 2>&1; then
    echo "ESCAPED_MUTANT $name" >&2
    return 1
  fi
  grep -Fq 'WIRE_REFINEMENT_MISMATCH' "$root/evidence/formal/wire-$name.log" || {
    echo "No actual bounded counterexample for $name" >&2
    return 1
  }
  printf 'mutant_%s_sha256=%s\n' "$name" \
    "$(sha256sum "$work/native/attoxp_wire.c" | cut -d' ' -f1)" \
    >> "$root/evidence/formal/wire-provenance.txt"
  echo "KILLED $name"
}
mutant operation_count_bypass \
  'if (seen != operation_count) return AXP_UI_BAD_ARGUMENT;' \
  'if (0 && seen != operation_count) return AXP_UI_BAD_ARGUMENT;'
mutant dangling_parent_bypass \
  'if (!valid_id(op.parent) || !t->nodes[op.parent].live ||
              !is_container(t->nodes[op.parent].kind))' \
  'if (!valid_id(op.parent) || (0 && !t->nodes[op.parent].live) ||
              (0 && !is_container(t->nodes[op.parent].kind)))'
test "$original" = "$(sha256sum "$source" | cut -d' ' -f1)"
printf '%s\n' 'MODEL_CLASS=NATIVE_WIRE_REFINEMENT' \
  'ATTO_COMPILER_GUEST=NOT_EXECUTED' >> "$root/evidence/formal/wire-provenance.txt"
