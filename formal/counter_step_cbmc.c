/* CBMC runs the SAME step used by the production native C transaction engine.
 * Independent integer-domain oracle checks opcode, signed decode, quota and
 * no output mutation on failure. One symbolic operation over all 40 input
 * bytes plus a symbolic bounded current counter.
 */
#include "../native/attoxp_counter_step.h"
#include <assert.h>
#include <stdint.h>

extern int64_t nondet_i64(void);
extern uint8_t nondet_u8(void);
extern void __CPROVER_assume(_Bool);

int main(void) {
  const int64_t current=nondet_i64();
  /* Include the entire int64 domain; invalid current must fail closed. */
  uint8_t bytes[5];
  for (unsigned i=0;i<5;i++) bytes[i]=nondet_u8();
  int64_t result=INT64_MIN;
  axp_ui_result actual=axp_counter_decode_step(current,bytes,&result);

  const int64_t unsigned_value=(int64_t)bytes[1] +
    (int64_t)bytes[2]*256LL +
    (int64_t)bytes[3]*65536LL +
    (int64_t)bytes[4]*16777216LL;
  const int64_t n=(bytes[4] & 0x80u)
    ? unsigned_value - 4294967296LL : unsigned_value;
  int64_t expected_count=current;
  axp_ui_result expected_status=AXP_UI_OK;
  if (current < AXP_COUNTER_MIN || current > AXP_COUNTER_MAX) expected_status=AXP_UI_QUOTA;
  else if (bytes[0]==1u) expected_count=current+n;
  else if(bytes[0]==2u) expected_count=n;
  else if(bytes[0]==3u && n==0) expected_count=0;
  else expected_status=AXP_UI_BAD_ARGUMENT;
  if(expected_status==AXP_UI_OK &&
     (expected_count < AXP_COUNTER_MIN || expected_count > AXP_COUNTER_MAX))
    expected_status=AXP_UI_QUOTA;

  assert(actual == expected_status);
  if (actual==AXP_UI_OK) {
    assert(result==expected_count);
    assert(result>=AXP_COUNTER_MIN && result<=AXP_COUNTER_MAX);
  } else {
    assert(result==INT64_MIN); /* atomic failure, no output write */
  }
  return 0;
}
