/* Native C differential oracle for the production counter step. */
#include "../native/attoxp_counter_step.h"
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>

#if defined(NDEBUG)
#error "assertions must be enabled in production C oracle tests"
#endif

static void encode(uint8_t buf[5],uint8_t operation,int32_t n) {
  const uint32_t bits=(uint32_t)n;
  buf[0]=operation;
  for(int i=0;i<4;i++)buf[i+1]=(uint8_t)(bits>>(8*i));
}
int main(void) {
  const int32_t values[]={
    INT32_MIN,-1000001,-1000000,-42,-1,0,1,42,1000000,1000001,INT32_MAX
  };
  const int64_t currents[]={INT64_MIN,-1000001,-1000000,-1,0,1,1000000,1000001,INT64_MAX};
  const uint8_t ops[]={1,2,3,99};
  unsigned checked=0;
  for(unsigned a=0;a<sizeof(currents)/sizeof(currents[0]);a++)
    for(unsigned b=0;b<sizeof(values)/sizeof(values[0]);b++)
      for(unsigned c=0;c<sizeof(ops)/sizeof(ops[0]);c++) {
        uint8_t buf[5];
        encode(buf,ops[c],values[b]);
        int64_t observed=INT64_MIN;
        const axp_ui_result status=axp_counter_decode_step(currents[a],buf,&observed);
        int64_t expected=currents[a];
        axp_ui_result verdict=AXP_UI_OK;
        if(currents[a]<AXP_COUNTER_MIN || currents[a]>AXP_COUNTER_MAX) verdict=AXP_UI_QUOTA;
        else if(ops[c]==1)expected+=values[b];
        else if(ops[c]==2)expected=values[b];
        else if(ops[c]==3 && values[b]==0)expected=0;
        else verdict=AXP_UI_BAD_ARGUMENT;
        if(verdict==AXP_UI_OK &&
            (expected<AXP_COUNTER_MIN || expected>AXP_COUNTER_MAX))
          verdict=AXP_UI_QUOTA;
        assert(status==verdict);
        assert(status!=AXP_UI_OK ? observed==INT64_MIN : observed==expected);
        checked++;
      }
  assert(checked==396);
  puts("PASS: 396 native C production counter oracle vectors");
  return 0;
}
