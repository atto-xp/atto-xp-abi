#include "../include/attoxp_counter_engine_v1.h"
#include <assert.h>
#if defined(NDEBUG)
#error "AttoXP security tests require active assertions; compile with -UNDEBUG"
#endif
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void encode(uint8_t out[5], uint8_t op, int32_t number) {
  uint32_t u = (uint32_t)number;
  out[0] = op;
  for (int i=0; i<4; i++) out[i+1] = (uint8_t)(u >> (8*i));
}
static axp_ui_batch_v1 batch(axp_ui_handle_v1 h, uint8_t *payload,
                             uint32_t operations, uint64_t revision,
                             uint64_t request) {
  axp_ui_batch_v1 b = {0};
  b.struct_size = sizeof(b);
  b.scene = h;
  b.expected_revision = revision;
  b.request_id = request;
  b.encoded_data = payload;
  b.encoded_size = operations * 5u;
  b.operation_count = operations;
  return b;
}
typedef struct {
  axp_host_engine_v1 *host;
  axp_host_actor_v1 actor;
  axp_ui_batch_v1 command;
  axp_ui_result outcome;
} thread_args;
static void *wrong_thread(void *pointer) {
  thread_args *t = (thread_args *)pointer;
  int64_t count=0; uint64_t revision=0;
  t->outcome = axp_host_apply_v1(t->host,&t->actor,&t->command,
                                 &count,&revision);
  return NULL;
}
int main(void) {
  axp_host_engine_v1 host;
  assert(axp_host_init_v1(&host) == AXP_UI_OK);
  axp_host_actor_v1 actor={1,101,7,1};
  axp_ui_handle_v1 handle={0};
  assert(axp_host_open_v1(&host,&actor,&handle)==AXP_UI_OK);
  assert(handle.generation==1);
  assert(handle.nonce_hi || handle.nonce_lo);
  assert(axp_host_open_v1(&host,&actor,&handle)==AXP_UI_CLOSED_SCENE);

  uint8_t command[10]={0};
  encode(command,1,40);
  encode(command+5,1,2);
  axp_ui_batch_v1 b = batch(handle,command,2,0,1);
  int64_t count=-99;
  uint64_t revision=999;
  assert(axp_ui_submit_v1(&b)==AXP_UI_DENIED_CAPABILITY);
  assert(axp_host_apply_v1(&host,&actor,&b,&count,&revision)==AXP_UI_OK);
  assert(count==42 && revision==1);
  assert(axp_host_apply_v1(&host,&actor,&b,&count,&revision)==AXP_UI_REVISION);

  axp_host_actor_v1 other={1,101,8,1};
  axp_ui_batch_v1 next = batch(handle,command,2,1,2);
  assert(axp_host_apply_v1(&host,&other,&next,&count,&revision)==AXP_UI_WRONG_OWNER);
  /* No unauthorized pointer access before actor authorization. This is NOT
   * permission to pass unreadable pointers with a valid authenticated actor. */
  next.encoded_data=(const uint8_t *)(uintptr_t)1u;
  assert(axp_host_apply_v1(&host,&other,&next,&count,&revision)==AXP_UI_WRONG_OWNER);
  next.encoded_data=command;
  actor.ui_capability=0;
  assert(axp_host_apply_v1(&host,&actor,&next,&count,&revision)==AXP_UI_DENIED_CAPABILITY);
  actor.ui_capability=2;
  assert(axp_host_apply_v1(&host,&actor,&next,&count,&revision)==AXP_UI_BAD_ARGUMENT);
  actor.ui_capability=1;

  /* A malformed FINAL command in a full 256-op batch must not commit any
   * of the first 255 operations. Failed requests never advance revision. */
  uint8_t full_batch[256u * 5u];
  for (uint32_t i=0; i<256u; ++i) encode(full_batch + i*5u,1,1);
  full_batch[255u*5u] = 99u;
  axp_ui_batch_v1 full = batch(handle,full_batch,256u,1,2);
  assert(axp_host_apply_v1(&host,&actor,&full,&count,&revision)==AXP_UI_BAD_ARGUMENT);
  assert(axp_host_read_v1(&host,&actor,handle,&count,&revision)==AXP_UI_OK);
  assert(count==42 && revision==1);

  uint8_t bad[10];
  encode(bad,1,3);
  encode(bad+5,99,0); /* invalid FINAL operation must roll back first */
  next = batch(handle,bad,2,1,2);
  assert(axp_host_apply_v1(&host,&actor,&next,&count,&revision)==AXP_UI_BAD_ARGUMENT);
  assert(axp_host_read_v1(&host,&actor,handle,&count,&revision)==AXP_UI_OK);
  assert(count==42 && revision==1);

  uint8_t huge[5]; encode(huge,1,1000001);
  next = batch(handle,huge,1,1,2);
  assert(axp_host_apply_v1(&host,&actor,&next,&count,&revision)==AXP_UI_QUOTA);
  assert(axp_host_read_v1(&host,&actor,handle,&count,&revision)==AXP_UI_OK);
  assert(count==42 && revision==1);

  axp_ui_handle_v1 stale=handle; stale.generation++;
  next = batch(stale,command,2,1,2);
  assert(axp_host_apply_v1(&host,&actor,&next,&count,&revision)==AXP_UI_STALE);
  next = batch(handle,command,2,1,2);
  pthread_t tid;
  thread_args args={&host,actor,next,AXP_UI_OK};
  assert(pthread_create(&tid,NULL,wrong_thread,&args)==0);
  assert(pthread_join(tid,NULL)==0);
  assert(args.outcome==AXP_UI_WRONG_THREAD);

  assert(axp_host_close_v1(&host,&actor,handle)==AXP_UI_OK);
  assert(axp_host_apply_v1(&host,&actor,&next,&count,&revision)==AXP_UI_STALE);
  assert(axp_host_close_v1(&host,&actor,handle)==AXP_UI_STALE);
  assert(axp_host_open_v1(&host,&actor,&handle)==AXP_UI_CLOSED_SCENE);
  assert(axp_host_destroy_v1(&host)==AXP_UI_OK);
  puts("42");
  return 0;
}
