/* Finite differential testing of REAL native C counter engine.
 * 4^2 operation pairs x 7^2 values = 784 two-command transactions.
 * Not a compiled AttoLang guest, native widget, or unbounded proof. */
#include "../include/attoxp_counter_engine_v1.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#if defined(NDEBUG)
#error "Counter refinement checks require active assertions"
#endif

static const int32_t values[] = {-1000001, -42, -1, 0, 1, 42, 1000001};
static const uint8_t operations[] = {1, 2, 3, 99};

static void encode(uint8_t bytes[5], uint8_t opcode, int32_t number) {
  const uint32_t n = (uint32_t)number;
  bytes[0] = opcode;
  for (unsigned byte = 0; byte < 4; ++byte)
    bytes[byte + 1] = (uint8_t)(n >> (byte * 8));
}
static axp_ui_batch_v1 request(axp_ui_handle_v1 handle,
                               const uint8_t *bytes, uint32_t count,
                               uint64_t revision, uint64_t request_id) {
  axp_ui_batch_v1 b = {0};
  b.struct_size = sizeof(b);
  b.scene = handle;
  b.expected_revision = revision;
  b.request_id = request_id;
  b.operation_count = count;
  b.encoded_data = bytes;
  b.encoded_size = count * AXP_COUNTER_WIRE_OP_BYTES;
  return b;
}

static axp_ui_result oracle(const uint8_t opcodes[2],
                            const int32_t numbers[2], int64_t *final_count) {
  int64_t next = 0;
  for (unsigned index = 0; index < 2; ++index) {
    const int64_t n = numbers[index];
    switch (opcodes[index]) {
      case 1: next += n; break;
      case 2: next = n; break;
      case 3:
        if (n != 0) return AXP_UI_BAD_ARGUMENT;
        next = 0; break;
      default: return AXP_UI_BAD_ARGUMENT;
    }
    if (next < AXP_COUNTER_MIN || next > AXP_COUNTER_MAX)
      return AXP_UI_QUOTA;
  }
  *final_count = next;
  return AXP_UI_OK;
}

static void one_case(uint8_t first, uint8_t second, int32_t a, int32_t b) {
  axp_host_engine_v1 host;
  const axp_host_actor_v1 actor = {1, 23, 17, 1};
  const axp_host_actor_v1 foreign = {1, 23, 18, 1};
  const axp_host_actor_v1 denied = {1, 23, 17, 0};
  axp_ui_handle_v1 handle = {0};
  assert(axp_host_init_v1(&host) == AXP_UI_OK);
  assert(axp_host_open_v1(&host, &actor, &handle) == AXP_UI_OK);
  uint8_t encoded[10];
  encode(encoded, first, a);
  encode(encoded + 5, second, b);
  const axp_ui_batch_v1 candidate = request(handle, encoded, 2, 0, 1);
  int64_t observed = 777, expected_count = 0;
  uint64_t observed_revision = 999;
  const uint8_t ops[2] = {first, second};
  const int32_t nums[2] = {a, b};
  const axp_ui_result expected = oracle(ops, nums, &expected_count);

  assert(axp_host_apply_v1(&host, &foreign, &candidate,
                           &observed, &observed_revision) == AXP_UI_WRONG_OWNER);
  assert(axp_host_apply_v1(&host, &denied, &candidate,
                           &observed, &observed_revision) == AXP_UI_DENIED_CAPABILITY);
  assert(observed == 777 && observed_revision == 999);
  const axp_ui_result result = axp_host_apply_v1(
    &host, &actor, &candidate, &observed, &observed_revision);
  assert(result == expected);
  if (result == AXP_UI_OK) {
    assert(observed == expected_count && observed_revision == 1);
    assert(axp_host_apply_v1(&host, &actor, &candidate,
                             &observed, &observed_revision) == AXP_UI_REVISION);
  } else {
    /* An invalid tail MUST NOT commit a valid prefix or consume a request ID. */
    assert(observed == 777 && observed_revision == 999);
  }
  int64_t live_count = -777;
  uint64_t live_revision = 999;
  assert(axp_host_read_v1(&host, &actor, handle,
                          &live_count, &live_revision) == AXP_UI_OK);
  assert(live_count == (result == AXP_UI_OK ? expected_count : 0));
  assert(live_revision == (result == AXP_UI_OK ? 1u : 0u));
  if (result != AXP_UI_OK) {
    uint8_t valid[5];
    encode(valid, 1, 1);
    axp_ui_batch_v1 retry = request(handle, valid, 1, 0, 1);
    assert(axp_host_apply_v1(&host, &actor, &retry,
                             &observed, &observed_revision) == AXP_UI_OK);
    assert(observed == 1 && observed_revision == 1);
  }
  assert(axp_host_close_v1(&host, &actor, handle) == AXP_UI_OK);
  assert(axp_host_destroy_v1(&host) == AXP_UI_OK);
}

int main(void) {
  unsigned checked = 0;
  for (unsigned op1 = 0; op1 < 4; ++op1)
    for (unsigned op2 = 0; op2 < 4; ++op2)
      for (unsigned a = 0; a < 7; ++a)
        for (unsigned b = 0; b < 7; ++b) {
          one_case(operations[op1], operations[op2], values[a], values[b]);
          checked++;
        }
  assert(checked == 784);
  puts("PASS: 784 native C counter transaction models; no guest or device claim");
  return 0;
}
