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
  /* Null public handles are rejected without dereferencing. */
  axp_wire_writer_init(NULL, storage, sizeof storage);
  axp_wire_write_create(NULL, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_set_text(NULL, 1, NULL, 0);
  axp_wire_write_set_action(NULL, 1, 42);
  axp_wire_write_remove(NULL, 1);
  axp_wire_tree_init(NULL);
  axp_wire_cursor_init(NULL, storage, sizeof storage);
}

static void rejected_batch_preserves_output_tree(void) {
  uint8_t bad[5] = {AXP_WIRE_REMOVE, 0, 0, 0, 1};
  axp_wire_tree before, after, snapshot;
  axp_wire_tree_init(&before);
  memset(&after, 0xA5, sizeof after);
  snapshot = after;
  assert(axp_wire_validate(&before, bad, sizeof bad, 1, &after) ==
         AXP_UI_BAD_ARGUMENT);
  assert(memcmp(&after, &snapshot, sizeof after) == 0);

  uint8_t good[24];
  axp_wire_writer w;
  axp_wire_writer_init(&w, good, sizeof good);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  assert(!w.overflowed && w.op_count == 1);
  assert(axp_wire_validate(&before, good, w.size, 1, &after) == AXP_UI_OK);
  assert(after.nodes[1].live && after.live_count == 1);
  assert(!before.nodes[1].live && before.live_count == 0);
}

int main(void) {
  int status = cursor_fail_closed();
  if (status) return status;
  poisoned_writer_refuses_to_write();
  rejected_batch_preserves_output_tree();
  puts("ATTOXP_NATIVE_WIRE_BOUNDARY_PASS");
  return 0;
}
