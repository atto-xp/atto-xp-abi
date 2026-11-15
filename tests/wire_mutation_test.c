#include "../include/attoxp_wire_v1.h"
#include <assert.h>
#if defined(NDEBUG)
#error "Wire mutation evidence requires enabled assertions"
#endif
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint64_t seed = UINT64_C(0x6a09e667f3bcc909);
static uint32_t next32(void) {
  seed ^= seed << 13;
  seed ^= seed >> 7;
  seed ^= seed << 17;
  return (uint32_t)(seed >> 16);
}

static void check_result(const axp_wire_tree *before,
                         const axp_wire_tree *after,
                         axp_ui_result status) {
  /* Invalid trials may alter staging memory, never the live input. */
  assert(before->live_count == 0);
  assert(!before->nodes[1].live);
  if (status == AXP_UI_OK) {
    assert(after->live_count >= 1);
    assert(after->live_count <= AXP_UI_MAX_NODES);
    assert(after->nodes[1].live);
    assert(after->nodes[1].parent == 0);
    for (uint32_t i=2; i<=AXP_UI_MAX_NODES; ++i)
      if (after->nodes[i].live) {
        assert(after->nodes[i].parent >= 1);
        assert(after->nodes[i].parent <= AXP_UI_MAX_NODES);
        assert(after->nodes[after->nodes[i].parent].live);
      }
  }
}

int main(void) {
  uint8_t base[128] = {0};
  axp_wire_writer writer;
  axp_wire_writer_init(&writer, base, sizeof(base));
  axp_wire_write_create(&writer, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(&writer, AXP_NODE_TEXT, 2, 1, 0,
                        (const uint8_t *)"count 42", 8);
  assert(!writer.overflowed);
  assert(writer.op_count == 2);

  axp_wire_tree before, after;
  axp_wire_tree_init(&before);
  assert(axp_wire_validate(&before,base,writer.size,2,&after) == AXP_UI_OK);
  check_result(&before,&after,AXP_UI_OK);
  const axp_wire_tree unmodified = before;
  /* An in-place output would corrupt the live tree on a later invalid op. */
  assert(axp_wire_validate(&before,base,writer.size,2,&before) ==
         AXP_UI_BAD_ARGUMENT);
  assert(memcmp(&before,&unmodified,sizeof(before)) == 0);

  /* Partially overlapping before/after trees are equally forbidden.
   * A pointer equality check alone would permit undefined memcpy overlap. */
  union {
    axp_wire_tree aligned[2];
    uint8_t bytes[2 * sizeof(axp_wire_tree)];
  } storage;
  memset(&storage, 0, sizeof(storage));
  axp_wire_tree *live = &storage.aligned[0];
  axp_wire_tree *partial =
      (axp_wire_tree *)(void *)(storage.bytes + _Alignof(axp_wire_tree));
  axp_wire_tree_init(live);
  assert(axp_wire_validate(live, base, writer.size, 2, partial) ==
         AXP_UI_BAD_ARGUMENT);
  assert(memcmp(live, &unmodified, sizeof(*live)) == 0);

  /* Byte input cannot alias the output staging tree: the snapshot memcpy
   * would otherwise clobber the serialized batch before parsing it. */
  axp_wire_tree stage;
  memset(&stage, 0, sizeof(stage));
  memcpy(&stage, base, writer.size);
  const axp_wire_tree staged_snapshot = stage;
  assert(axp_wire_validate(&before, (const uint8_t *)&stage,
                           writer.size, 2, &stage) == AXP_UI_BAD_ARGUMENT);
  assert(memcmp(&stage, &staged_snapshot, sizeof(stage)) == 0);
  assert(memcmp(&before, &unmodified, sizeof(before)) == 0);

  /* Public parser/writer helpers must fail closed on invalid input. */
  assert(!axp_wire_valid_text(NULL, 1));
  axp_wire_cursor cursor;
  axp_wire_op op;
  axp_wire_cursor_init(&cursor, base, writer.size);
  cursor.offset = cursor.size + 1;
  assert(axp_wire_next(&cursor, &op) == -1);
  assert(axp_wire_next(NULL, &op) == -1);
  assert(axp_wire_next(&cursor, NULL) == -1);
  axp_wire_writer_init(&writer, base, sizeof(base));
  axp_wire_write_set_text(&writer, 2, NULL, 2);
  assert(writer.overflowed);
  axp_wire_writer_init(&writer, base, sizeof(base));
  axp_wire_write_create(&writer, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(&writer, AXP_NODE_TEXT, 2, 1, 0,
                        (const uint8_t *)"count 42", 8);

  /* Mutate each valid byte through 16 deterministic value changes.
   * This is not an assumption that each mutation must be rejected; any
   * accepted mutation must still establish a structurally sound scene. */
  for (size_t pos=0; pos<writer.size; ++pos) {
    for (uint32_t variation=0; variation<16; ++variation) {
      uint8_t buf[128] = {0};
      memcpy(buf, base, writer.size);
      buf[pos] ^= (uint8_t)(1u << (variation & 7u));
      if (variation & 8u) buf[pos] ^= (uint8_t)next32();
      const axp_ui_result s =
          axp_wire_validate(&before,buf,writer.size,2,&after);
      assert(memcmp(&before,&unmodified,sizeof(before)) == 0);
      check_result(&before,&after,s);
    }
  }

  /* Randomized malformed bytes exercise byte-length and operation budgets
   * under ASan/UBSan; a valid result must satisfy the same invariants. */
  for (uint32_t trial=0; trial<2048; ++trial) {
    uint8_t buf[96];
    const size_t size=(size_t)(next32()%sizeof(buf))+1u;
    for (size_t j=0; j<size; ++j) buf[j]=(uint8_t)next32();
    const uint32_t ops=1u+(next32()%8u);
    const axp_ui_result s=axp_wire_validate(&before,buf,size,ops,&after);
    assert(memcmp(&before,&unmodified,sizeof(before)) == 0);
    check_result(&before,&after,s);
  }
  puts("ATTOXP_WIRE_MUTATION_ASAN_GATE_PASS");
  return 0;
}
