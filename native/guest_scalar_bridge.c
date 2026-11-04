#include "../include/attoxp_counter_engine_v1.h"
#include <stdint.h>
#include <string.h>

/*
 * Native host owns and authenticates the actor/scene/capability context.
 * Only a scalar value is returned by the guest's compiled entrypoint;
 * no guest pointer, identity, closure or callable is passed into the ABI.
 * The guest main symbol must come from a separately verified compiler object.
 */
extern int32_t axp_guest_main(void);

static void encode_set(uint8_t bytes[5],int32_t value) {
  const uint32_t u=(uint32_t)value;
  bytes[0]=2u;
  for(unsigned i=0;i<4u;i++)bytes[i+1u]=(uint8_t)(u>>(i*8u));
}
int main(void) {
  const int32_t guest_value=axp_guest_main();
  /* The counter fixture is expected to return exactly 42. This is an
   * output conformance gate, not an authority proof about guest code. */
  if(guest_value!=42) return 126;
  axp_host_engine_v1 host;
  const axp_host_actor_v1 actor={101u,202u,303u,1};
  axp_ui_handle_v1 handle={0};
  if(axp_host_init_v1(&host)!=AXP_UI_OK) return 125;
  if(axp_host_open_v1(&host,&actor,&handle)!=AXP_UI_OK) {
    (void)axp_host_destroy_v1(&host);
    return 125;
  }
  uint8_t encoded[5]={0};
  encode_set(encoded,guest_value);
  axp_ui_batch_v1 batch;
  memset(&batch,0,sizeof(batch));
  batch.struct_size=(uint32_t)sizeof(batch);
  batch.scene=handle;
  batch.expected_revision=0;
  batch.request_id=1;
  batch.encoded_data=encoded;
  batch.encoded_size=(uint32_t)sizeof(encoded);
  batch.operation_count=1;
  int64_t value=-1;
  uint64_t revision=0;
  const axp_ui_result result=axp_host_apply_v1(
    &host,&actor,&batch,&value,&revision);
  int64_t observed=-1;
  uint64_t observed_revision=0;
  const axp_ui_result read_status=axp_host_read_v1(
    &host,&actor,handle,&observed,&observed_revision);
  const axp_ui_result closed=axp_host_close_v1(&host,&actor,handle);
  const axp_ui_result destroyed=axp_host_destroy_v1(&host);
  if(result!=AXP_UI_OK || read_status!=AXP_UI_OK ||
     closed!=AXP_UI_OK || destroyed!=AXP_UI_OK ||
     value!=42 || observed!=42 || revision!=1 || observed_revision!=1)
    return 125;
  return (int)value;
}
