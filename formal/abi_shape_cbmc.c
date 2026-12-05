/* CBMC proof harness for the ACTUAL public ABI shape validator.
 * Scope: one symbolic call, no host engine concurrency or guest execution.
 */
#include "../include/attoxp_ui_abi_v1.h"
#include <assert.h>
#include <stdint.h>

extern uint32_t nondet_uint(void);
extern uint64_t nondet_ull(void);
extern unsigned char nondet_uchar(void);

int main(void) {
  axp_ui_batch_v1 batch = {0};
  batch.struct_size = nondet_uint();
  batch.reserved_zero = nondet_uint();
  batch.scene.generation = nondet_ull();
  batch.scene.nonce_hi = nondet_ull();
  batch.scene.nonce_lo = nondet_ull();
  batch.operation_count = nondet_uint();
  batch.encoded_size = nondet_uint();
  unsigned char byte = nondet_uchar();
  batch.encoded_data = nondet_uchar() ? &byte : 0;

  const _Bool expected = batch.struct_size == sizeof(batch) &&
    batch.reserved_zero == 0u && batch.scene.generation != 0u &&
    (batch.scene.nonce_hi != 0u || batch.scene.nonce_lo != 0u) &&
    batch.encoded_data != 0 && batch.encoded_size >= 1u &&
    batch.encoded_size <= 65536u && batch.operation_count >= 1u &&
    batch.operation_count <= 256u;
  assert(!!axp_ui_valid_batch_shape(&batch) == expected);
  if (axp_ui_valid_batch_shape(&batch)) {
    assert(batch.struct_size == sizeof(batch));
    assert(batch.reserved_zero == 0u);
    assert(batch.scene.generation != 0u);
    assert(batch.scene.nonce_hi != 0u || batch.scene.nonce_lo != 0u);
    assert(batch.encoded_data != 0);
    assert(batch.encoded_size >= 1u && batch.encoded_size <= 65536u);
    assert(batch.operation_count >= 1u && batch.operation_count <= 256u);
  }
  /* Non-vacuous valid witnesses are supplied by native regression tests. */
  return 0;
}
