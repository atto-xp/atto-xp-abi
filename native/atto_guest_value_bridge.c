#include "../include/attoxp_counter_engine_v1.h"
#include <stdint.h>
#include <string.h>

/* Trusted native adapter, NOT a guest-callable capability constructor.
 * Only the scalar result of a compiler-produced AttoLang guest crosses this
 * boundary. App/scene/actor/capability and handles stay host-owned. */
int axp_guest_value_to_counter_v1(int guest_value) {
  if (guest_value < AXP_COUNTER_MIN || guest_value > AXP_COUNTER_MAX)
    return 125;
  axp_host_engine_v1 host;
  const axp_host_actor_v1 actor = {1u, 42u, 7u, 1};
  axp_ui_handle_v1 token = {0, 0, 0};
  if (axp_host_init_v1(&host) != AXP_UI_OK) return 125;
  if (axp_host_open_v1(&host, &actor, &token) != AXP_UI_OK) {
    (void)axp_host_destroy_v1(&host);
    return 125;
  }
  const uint32_t u = (uint32_t)(int32_t)guest_value;
  const uint8_t wire[5] = {
    1u, (uint8_t)u, (uint8_t)(u >> 8),
    (uint8_t)(u >> 16), (uint8_t)(u >> 24)
  };
  axp_ui_batch_v1 batch;
  memset(&batch, 0, sizeof(batch));
  batch.struct_size = sizeof(batch);
  batch.scene = token;
  batch.expected_revision = 0;
  batch.request_id = 1;
  batch.encoded_data = wire;
  batch.encoded_size = sizeof(wire);
  batch.operation_count = 1;
  int64_t count = -1;
  uint64_t revision = 0;
  const axp_ui_result applied =
      axp_host_apply_v1(&host, &actor, &batch, &count, &revision);
  const axp_ui_result closed = axp_host_close_v1(&host, &actor, token);
  const axp_ui_result destroyed = axp_host_destroy_v1(&host);
  if (applied != AXP_UI_OK || closed != AXP_UI_OK ||
      destroyed != AXP_UI_OK || count != guest_value || revision != 1)
    return 125;
  return guest_value;
}
