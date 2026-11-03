#include "../include/attoxp_counter_engine_v1.h"
#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <string.h>
#if defined(__linux__)
#include <sys/random.h>
#elif defined(__APPLE__)
#include <stdlib.h>
#endif

static int actor_valid(const axp_host_actor_v1 *a) {
  return a && a->app && a->scene && a->actor;
}
static int same_handle(axp_ui_handle_v1 a, axp_ui_handle_v1 b) {
  return a.nonce_hi == b.nonce_hi &&
    a.nonce_lo == b.nonce_lo && a.generation == b.generation;
}
static int same_owner(const axp_host_actor_v1 *a, const axp_host_actor_v1 *b) {
  return a->app == b->app && a->scene == b->scene && a->actor == b->actor;
}
static int on_ui_thread(axp_host_engine_v1 *h) {
  return pthread_equal(pthread_self(), h->ui_thread) != 0;
}
static int random_nonce(uint64_t words[2]) {
#if defined(__linux__)
  unsigned char *p = (unsigned char *)words;
  size_t remaining = sizeof(uint64_t) * 2u;
  while (remaining) {
    ssize_t n = getrandom(p, remaining, 0);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return 0;
    p += (size_t)n;
    remaining -= (size_t)n;
  }
#elif defined(__APPLE__)
  arc4random_buf(words, sizeof(uint64_t) * 2u);
#else
  (void)words;
  return 0; /* No insecure random fallback. */
#endif
  return words[0] != 0 || words[1] != 0;
}
static axp_host_scene_v1 *lookup(axp_host_engine_v1 *h,
                                  axp_ui_handle_v1 token) {
  for (uint32_t i = 0; i < h->used; i++) {
    if (same_handle(h->scenes[i].token, token)) return &h->scenes[i];
  }
  return NULL;
}
static axp_ui_result authorize(axp_host_scene_v1 *scene,
                                const axp_host_actor_v1 *actor) {
  if (!scene || !scene->live) return AXP_UI_STALE;
  if (!same_owner(&scene->owner, actor)) return AXP_UI_WRONG_OWNER;
  if (!actor->ui_capability) return AXP_UI_DENIED_CAPABILITY;
  return AXP_UI_OK;
}

/* The legacy unbound entrypoint has no authenticated actor or host context:
 * it is deliberately linked but cannot authorize any transaction. */
axp_ui_result axp_ui_submit_v1(const axp_ui_batch_v1 *batch) {
  (void)batch;
  return AXP_UI_DENIED_CAPABILITY;
}
axp_ui_result axp_host_init_v1(axp_host_engine_v1 *host) {
  if (!host) return AXP_UI_BAD_ARGUMENT;
  memset(host, 0, sizeof(*host));
  if (pthread_mutex_init(&host->lock, NULL) != 0) return AXP_UI_QUARANTINED;
  host->ui_thread = pthread_self();
  host->initialized = 1;
  return AXP_UI_OK;
}
axp_ui_result axp_host_open_v1(axp_host_engine_v1 *host,
                               const axp_host_actor_v1 *actor,
                               axp_ui_handle_v1 *out) {
  if (!host || !host->initialized || !actor_valid(actor) || !out)
    return AXP_UI_BAD_ARGUMENT;
  if (!on_ui_thread(host)) return AXP_UI_WRONG_THREAD;
  if (!actor->ui_capability) return AXP_UI_DENIED_CAPABILITY;
  pthread_mutex_lock(&host->lock);
  if (host->used >= AXP_HOST_MAX_SCENES) {
    pthread_mutex_unlock(&host->lock);
    return AXP_UI_QUOTA;
  }
  for (uint32_t i = 0; i < host->used; i++) {
    if (host->scenes[i].owner.app == actor->app &&
        host->scenes[i].owner.scene == actor->scene) {
      pthread_mutex_unlock(&host->lock);
      return AXP_UI_CLOSED_SCENE; /* IDs never reused, even after close. */
    }
  }
  uint64_t nonce[2] = {0,0};
  if (!random_nonce(nonce)) {
    pthread_mutex_unlock(&host->lock);
    return AXP_UI_QUARANTINED;
  }
  for (uint32_t i = 0; i < host->used; i++) {
    if (host->scenes[i].token.nonce_hi == nonce[0] &&
        host->scenes[i].token.nonce_lo == nonce[1]) {
      pthread_mutex_unlock(&host->lock);
      return AXP_UI_QUARANTINED;
    }
  }
  axp_host_scene_v1 *s = &host->scenes[host->used++];
  s->token = (axp_ui_handle_v1){nonce[0], nonce[1], 1};
  s->owner = *actor;
  s->revision = 0;
  s->last_request = 0;
  s->counter = 0;
  s->live = 1;
  *out = s->token;
  pthread_mutex_unlock(&host->lock);
  return AXP_UI_OK;
}
axp_ui_result axp_host_apply_v1(axp_host_engine_v1 *host,
                                const axp_host_actor_v1 *actor,
                                const axp_ui_batch_v1 *batch,
                                int64_t *count_out, uint64_t *revision_out) {
  if (!host || !host->initialized || !actor_valid(actor) ||
      !axp_ui_valid_batch_shape(batch) || !count_out || !revision_out)
    return AXP_UI_BAD_ARGUMENT;
  if (!on_ui_thread(host)) return AXP_UI_WRONG_THREAD;
  if (batch->encoded_size != batch->operation_count * AXP_COUNTER_WIRE_OP_BYTES)
    return AXP_UI_BAD_ARGUMENT;
  /* Own an immutable command snapshot for the duration of this call.
   * No borrowed guest/native buffer is retained across the host boundary.
   * Caller must keep the original pointer readable until this copy ends. */
  uint8_t snapshot[ATTOXP_UI_MAX_OPS * AXP_COUNTER_WIRE_OP_BYTES];
  memcpy(snapshot, batch->encoded_data, batch->encoded_size);
  pthread_mutex_lock(&host->lock);
  axp_host_scene_v1 *s = lookup(host, batch->scene);
  axp_ui_result state = authorize(s, actor);
  if (state != AXP_UI_OK) {
    pthread_mutex_unlock(&host->lock);
    return state;
  }
  if (!batch->request_id || batch->request_id <= s->last_request ||
      batch->expected_revision != s->revision || s->revision == UINT64_MAX) {
    pthread_mutex_unlock(&host->lock);
    return AXP_UI_REVISION;
  }
  /* Decode the complete, bounded wire buffer and stage changes in a local.
   * No mutation to any live state occurs until all operations succeed. */
  int64_t next = s->counter;
  for (uint32_t i = 0; i < batch->operation_count; i++) {
    const uint8_t *p = snapshot + i * AXP_COUNTER_WIRE_OP_BYTES;
    uint32_t raw = (uint32_t)p[1] | ((uint32_t)p[2] << 8) |
                   ((uint32_t)p[3] << 16) | ((uint32_t)p[4] << 24);
    int64_t n = raw <= INT32_MAX ? (int64_t)raw : (int64_t)raw - 4294967296LL;
    if (p[0] == 1) next += n;          /* ADD */
    else if (p[0] == 2) next = n;     /* SET */
    else if (p[0] == 3 && n == 0) next = 0; /* RESET */
    else {
      pthread_mutex_unlock(&host->lock);
      return AXP_UI_BAD_ARGUMENT;
    }
    if (next < AXP_COUNTER_MIN || next > AXP_COUNTER_MAX) {
      pthread_mutex_unlock(&host->lock);
      return AXP_UI_QUOTA;
    }
  }
  s->counter = next;
  s->revision++;
  s->last_request = batch->request_id;
  *count_out = s->counter;
  *revision_out = s->revision;
  pthread_mutex_unlock(&host->lock);
  return AXP_UI_OK;
}
axp_ui_result axp_host_read_v1(axp_host_engine_v1 *host,
                               const axp_host_actor_v1 *actor,
                               axp_ui_handle_v1 token,
                               int64_t *count_out, uint64_t *revision_out) {
  if (!host || !host->initialized || !actor_valid(actor) ||
      !count_out || !revision_out) return AXP_UI_BAD_ARGUMENT;
  if (!on_ui_thread(host)) return AXP_UI_WRONG_THREAD;
  pthread_mutex_lock(&host->lock);
  axp_host_scene_v1 *s = lookup(host, token);
  axp_ui_result state = authorize(s, actor);
  if (state == AXP_UI_OK) {
    *count_out = s->counter;
    *revision_out = s->revision;
  }
  pthread_mutex_unlock(&host->lock);
  return state;
}
axp_ui_result axp_host_close_v1(axp_host_engine_v1 *host,
                                const axp_host_actor_v1 *actor,
                                axp_ui_handle_v1 token) {
  if (!host || !host->initialized || !actor_valid(actor))
    return AXP_UI_BAD_ARGUMENT;
  if (!on_ui_thread(host)) return AXP_UI_WRONG_THREAD;
  pthread_mutex_lock(&host->lock);
  axp_host_scene_v1 *s = lookup(host, token);
  axp_ui_result state = AXP_UI_STALE;
  if (s && s->live) {
    if (!same_owner(&s->owner, actor)) state = AXP_UI_WRONG_OWNER;
    else {
      s->live = 0; /* Revocation does not prevent owner cleanup. */
      state = AXP_UI_OK;
    }
  }
  pthread_mutex_unlock(&host->lock);
  return state;
}
axp_ui_result axp_host_destroy_v1(axp_host_engine_v1 *host) {
  if (!host || !host->initialized) return AXP_UI_BAD_ARGUMENT;
  if (!on_ui_thread(host)) return AXP_UI_WRONG_THREAD;
  pthread_mutex_lock(&host->lock);
  for (uint32_t i = 0; i < host->used; i++) {
    if (host->scenes[i].live) {
      pthread_mutex_unlock(&host->lock);
      return AXP_UI_CLOSED_SCENE;
    }
  }
  host->initialized = 0;
  pthread_mutex_unlock(&host->lock);
  if (pthread_mutex_destroy(&host->lock) != 0) return AXP_UI_QUARANTINED;
  return AXP_UI_OK;
}
