#ifndef ATTOXP_COUNTER_STEP_H
#define ATTOXP_COUNTER_STEP_H

/* Shared by the production counter engine, native differential tests, and
 * CBMC. This is real arithmetic admission logic, not an independent model.
 * No output mutation on failure. Input snapshots must be validated and copied
 * by the authenticated caller before this function runs.
 */
#include "../include/attoxp_counter_engine_v1.h"
#include <stdint.h>
#include <limits.h>

static inline axp_ui_result axp_counter_decode_step(
    int64_t current, const uint8_t encoded[5], int64_t *out) {
  if (!encoded || !out) return AXP_UI_BAD_ARGUMENT;
  if (current < AXP_COUNTER_MIN || current > AXP_COUNTER_MAX)
    return AXP_UI_QUOTA;

  const uint32_t raw=(uint32_t)encoded[1] |
                     ((uint32_t)encoded[2] << 8) |
                     ((uint32_t)encoded[3] << 16) |
                     ((uint32_t)encoded[4] << 24);
  const int64_t n=raw <= INT32_MAX ? (int64_t)raw
                                   : (int64_t)raw - 4294967296LL;
  int64_t next=current;
  if (encoded[0]==1u) next += n; /* ADD */
  else if (encoded[0]==2u) next=n; /* SET */
  else if (encoded[0]==3u && n==0) next=0; /* RESET */
  else return AXP_UI_BAD_ARGUMENT;
  if (next < AXP_COUNTER_MIN || next > AXP_COUNTER_MAX)
    return AXP_UI_QUOTA;
  *out=next;
  return AXP_UI_OK;
}
#endif
