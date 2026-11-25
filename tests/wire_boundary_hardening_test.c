/*
 * Exercises the production wire C library directly, including malformed
 * public cursor/writer structs. Must run under ASan/UBSan on an exact head.
 */
#include "../include/attoxp_wire_v1.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int cursor_fail_closed(void) {
  const uint8_t remove[8] = {AXP_WIRE_REMOVE, 0, 0, 0, 1, 0, 0, 0};
  axp_wire_op op = {0};
  axp_wire_cursor c = {remove, sizeof remove, sizeof remove + 1u};
  if (axp_wire_next(&c, &op) != -1) {
    fputs("WIRE_CURSOR_FAIL_OPEN\n", stderr);
    return 91;
  }
  assert(c.offset == sizeof remove + 1u); /* rejected without mutation */
  assert(axp_wire_next(NULL, &op) == -1);
  assert(axp_wire_next(&c, NULL) == -1);
  c = (axp_wire_cursor){NULL, sizeof remove, 0};
  assert(axp_wire_next(&c, &op) == -1);
  c = (axp_wire_cursor){remove, sizeof remove, 0};
  assert(axp_wire_next(&c, &op) == 1 && op.code == AXP_WIRE_REMOVE && op.id == 1);
  assert(axp_wire_next(&c, &op) == 0);
  assert(axp_wire_valid_text(NULL, 0) == 1);
  assert(axp_wire_valid_text(NULL, 1) == 0);
  return 0;
}

static void poisoned_writer_refuses_to_write(void) {
  uint8_t storage[10];
  memset(storage, 0xA5, sizeof storage);
  axp_wire_writer w;
  axp_wire_writer_init(&w, storage + 1, 8);
  w.size = 9; /* corrupt internal state: must not underflow capacity-size */
  axp_wire_write_remove(&w, 1);
  assert(w.overflowed == 1);
  for (size_t i = 0; i < sizeof storage; i++) assert(storage[i] == 0xA5);
  axp_wire_writer_init(&w, NULL, 8);
  axp_wire_write_remove(&w, 1);
  assert(w.overflowed == 1);
  /* All calls after a failed write must remain fail-closed. */
  axp_wire_write_set_action(&w, 1, 42);
  assert(w.overflowed == 1);
  axp_wire_writer_init(&w, storage, sizeof storage);
  axp_wire_write_remove(&w, 1);
  assert(w.size == 8 && w.op_count == 1 && !w.overflowed);
}

int main(void) {
  int status = cursor_fail_closed();
  if (status) return status;
  poisoned_writer_refuses_to_write();
  puts("ATTOXP_NATIVE_WIRE_BOUNDARY_PASS");
  return 0;
}
