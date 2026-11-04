#include "../include/attoxp_ui_abi_v1.h"
#include <assert.h>
#if defined(NDEBUG)
#error "AttoXP security tests require active assertions; compile with -UNDEBUG"
#endif
#include <stdio.h>
int main(void) {
  const uint8_t payload[] = {1};
  axp_ui_abi_v1 version = {sizeof(axp_ui_abi_v1), 1, 0, 0};
  assert(axp_ui_valid_version(&version));
  version.major = 2;
  assert(!axp_ui_valid_version(&version));
  version.major = 1; version.minor = 1;
  assert(!axp_ui_valid_version(&version));
  version.minor = 0; version.reserved_zero = 1;
  assert(!axp_ui_valid_version(&version));
  assert(!axp_ui_valid_version(0));
  axp_ui_batch_v1 batch = {0};
  batch.struct_size = sizeof(batch);
  batch.scene = (axp_ui_handle_v1){123, 456, 1};
  batch.encoded_data = payload;
  batch.encoded_size = 1;
  batch.operation_count = 1;
  assert(axp_ui_valid_batch_shape(&batch));
  batch.encoded_size = ATTOXP_UI_MAX_BYTES + 1;
  assert(!axp_ui_valid_batch_shape(&batch));
  batch.encoded_size = 1; batch.operation_count = 0;
  assert(!axp_ui_valid_batch_shape(&batch));
  batch.operation_count = 1; batch.scene.generation = 0;
  assert(!axp_ui_valid_batch_shape(&batch));
  batch.scene.generation = 1; batch.reserved_zero = 1;
  assert(!axp_ui_valid_batch_shape(&batch));
  puts("ABI header host-shape tests: PASS (not an ABI-link/guest proof)");
  return 0;
}
