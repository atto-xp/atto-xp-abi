/* CBMC proof of the ACTUAL inline ABI admission predicate.
 * Symbolic inputs, not an AttoLang guest or native UIKit/Android rendering.
 * Run: cbmc formal/abi_shape_cbmc.c --function main --bounds-check --pointer-check
 */
#include "../include/attoxp_ui_abi_v1.h"
#include <assert.h>
#include <stdint.h>

extern uint32_t nondet_u32(void);
extern uint64_t nondet_u64(void);

int main(void) {
  axp_ui_batch_v1 b;
  b.struct_size = nondet_u32();
  b.reserved_zero = nondet_u32();
  b.scene.nonce_hi = nondet_u64();
  b.scene.nonce_lo = nondet_u64();
  b.scene.generation = nondet_u64();
  b.expected_revision = nondet_u64();
  b.request_id = nondet_u64();
  b.encoded_data = (const uint8_t *)(uintptr_t)nondet_u64();
  b.encoded_size = nondet_u32();
  b.operation_count = nondet_u32();

  if (axp_ui_valid_batch_shape(&b)) {
    assert(b.struct_size == sizeof(b));
    assert(b.reserved_zero == 0u);
    assert(b.scene.generation != 0u);
    assert(b.scene.nonce_hi != 0u || b.scene.nonce_lo != 0u);
    assert(b.encoded_data != (const uint8_t *)0);
    assert(b.encoded_size > 0u && b.encoded_size <= ATTOXP_UI_MAX_BYTES);
    assert(b.operation_count > 0u && b.operation_count <= ATTOXP_UI_MAX_OPS);
    /* Defined unsigned arithmetic must not wrap at v1 operation quota. */
    assert(b.operation_count * 5u <= ATTOXP_UI_MAX_BYTES);
  }
  return 0;
}
