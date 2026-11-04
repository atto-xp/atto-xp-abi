#include "../include/attoxp_counter_engine_v1.h"
#include <stdint.h>
#include <string.h>

/* C ABI entrypoint used by separately compiled LLVM IR.
 * Creates and closes its own trusted native host scene. No guest-created
 * owner or capability is accepted across this boundary. */
int axp_counter_42_v1(void) {
  axp_host_engine_v1 host;
  axp_host_actor_v1 actor = {1u, 42u, 7u, 1};
  axp_ui_handle_v1 token = {0,0,0};
  if(axp_host_init_v1(&host)!=AXP_UI_OK) return 125;
  if(axp_host_open_v1(&host,&actor,&token)!=AXP_UI_OK) {
    (void)axp_host_destroy_v1(&host);
    return 125;
  }
  const uint8_t wire[10]={1,40,0,0,0,1,2,0,0,0};
  axp_ui_batch_v1 batch;
  memset(&batch,0,sizeof(batch));
  batch.struct_size=sizeof(batch);
  batch.scene=token;
  batch.expected_revision=0;
  batch.request_id=1;
  batch.encoded_data=wire;
  batch.encoded_size=(uint32_t)sizeof(wire);
  batch.operation_count=2;
  int64_t value=-1;
  uint64_t revision=0;
  const axp_ui_result status=axp_host_apply_v1(&host,&actor,&batch,
                                                &value,&revision);
  const axp_ui_result closed=axp_host_close_v1(&host,&actor,token);
  const axp_ui_result destroyed=axp_host_destroy_v1(&host);
  if(status!=AXP_UI_OK || closed!=AXP_UI_OK || destroyed!=AXP_UI_OK ||
     value!=42 || revision!=1) return 125;
  return (int)value;
}
