/* Negative control: unsafe admission omitting lower bounds admits empty batches.
 * Expected CBMC result is VERIFICATION FAILED, not success. */
#include "../include/attoxp_ui_abi_v1.h"
#include <assert.h>
int main(void) {
  const axp_ui_batch_v1 b = {
    .struct_size = sizeof(axp_ui_batch_v1),
    .reserved_zero = 0,
    .scene = {.nonce_hi = 1u, .nonce_lo = 0u, .generation = 1u},
    .encoded_data = (const uint8_t *)1,
    .encoded_size = 0u,
    .operation_count = 0u
  };
  const int unsafe_admitted =
    b.encoded_size <= ATTOXP_UI_MAX_BYTES &&
    b.operation_count <= ATTOXP_UI_MAX_OPS;
  assert(!unsafe_admitted); /* Deliberately false: solver MUST find witness. */
  return 0;
}
