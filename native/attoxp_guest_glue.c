/* Binds the symbols exported by a compiled .atto guest to the function table.
 * Top-level `pub fnc` declarations lower to these exact unqualified names. */
#include "../include/attoxp_guest_abi_v1.h"

extern int64_t axp_guest_abi_major(void);
extern int64_t axp_guest_abi_minor(void);
extern int64_t axp_guest_init(void);
extern int64_t axp_guest_update(int64_t state, int64_t action);
extern int64_t axp_guest_node_count(int64_t state);
extern int64_t axp_guest_node_kind(int64_t state, int64_t node);
extern int64_t axp_guest_node_parent(int64_t state, int64_t node);
extern int64_t axp_guest_node_action(int64_t state, int64_t node);
extern int64_t axp_guest_node_text_len(int64_t state, int64_t node);
extern int64_t axp_guest_node_text_byte(int64_t state, int64_t node, int64_t pos);

const axp_guest_v1 *axp_guest_linked(void) {
  static const axp_guest_v1 guest = {
    axp_guest_abi_major,   axp_guest_abi_minor,   axp_guest_init,
    axp_guest_update,      axp_guest_node_count,  axp_guest_node_kind,
    axp_guest_node_parent, axp_guest_node_action, axp_guest_node_text_len,
    axp_guest_node_text_byte,
  };
  return &guest;
}
