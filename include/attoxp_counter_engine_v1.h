#ifndef ATTOXP_COUNTER_ENGINE_V1_H
#define ATTOXP_COUNTER_ENGINE_V1_H
#include "attoxp_ui_abi_v1.h"
#include <pthread.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Native, linked, bounded HEADLESS counter backend. Not UIKit/Android Views.
 * Host-only trusted actor context: never deserialize from guest data. */
#define AXP_HOST_MAX_SCENES 32u
#define AXP_COUNTER_MIN (-1000000LL)
#define AXP_COUNTER_MAX (1000000LL)
#define AXP_COUNTER_WIRE_OP_BYTES 5u

typedef struct axp_host_actor_v1 {
  uint64_t app;
  uint64_t scene;
  uint64_t actor;
  int ui_capability; /* independently established by host, not caller data */
} axp_host_actor_v1;
typedef struct axp_host_scene_v1 {
  axp_ui_handle_v1 token;
  axp_host_actor_v1 owner;
  uint64_t revision;
  uint64_t last_request;
  int64_t counter;
  int live;
} axp_host_scene_v1;
typedef struct axp_host_engine_v1 {
  pthread_mutex_t lock;
  pthread_t ui_thread;
  axp_host_scene_v1 scenes[AXP_HOST_MAX_SCENES];
  uint32_t used; /* append only: old identities never resurrect in this engine */
  int initialized;
} axp_host_engine_v1;

/* Entry points for trusted, native caller ONLY. All mutation and lifetime
 * controls require the initializing UI thread. Authenticated identity and
 * capabilities must be supplied by a real runtime in future adapters. */
axp_ui_result axp_host_init_v1(axp_host_engine_v1 *host);
axp_ui_result axp_host_open_v1(axp_host_engine_v1 *host,
                               const axp_host_actor_v1 *actor,
                               axp_ui_handle_v1 *out);
axp_ui_result axp_host_apply_v1(axp_host_engine_v1 *host,
                                const axp_host_actor_v1 *actor,
                                const axp_ui_batch_v1 *batch,
                                int64_t *count_out, uint64_t *revision_out);
axp_ui_result axp_host_read_v1(axp_host_engine_v1 *host,
                               const axp_host_actor_v1 *actor,
                               axp_ui_handle_v1 token,
                               int64_t *count_out, uint64_t *revision_out);
axp_ui_result axp_host_close_v1(axp_host_engine_v1 *host,
                                const axp_host_actor_v1 *actor,
                                axp_ui_handle_v1 token);
axp_ui_result axp_host_destroy_v1(axp_host_engine_v1 *host);
#ifdef __cplusplus
}
#endif
#endif
