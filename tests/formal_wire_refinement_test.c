/* Bounded independent oracle for the production wire parser, not an Atto guest. */
#include "../include/attoxp_wire_v1.h"
#include <stdio.h>
#include <string.h>
static int fail(unsigned long n, int ok, int expected) {
  fprintf(stderr, "WIRE_REFINEMENT_MISMATCH case=%lu observed=%d expected=%d\n",
          n, ok, expected);
  return 1;
}
int main(void) {
  uint8_t bytes[256];
  unsigned long cases=0, accepted=0;
  for (int has_child=0; has_child<=1; ++has_child)
  for (int parent=0; parent<=4; ++parent)
  for (unsigned reported=0; reported<=4; ++reported) {
    axp_wire_writer w;
    axp_wire_writer_init(&w,bytes,sizeof(bytes));
    axp_wire_write_create(&w,AXP_NODE_COLUMN,1,0,0,NULL,0);
    if(has_child)
      axp_wire_write_create(&w,AXP_NODE_TEXT,2,
        parent==4?9u:(uint32_t)parent,0,(const uint8_t *)"x",1);
    if(w.overflowed)return fail(cases,-1,0);
    axp_wire_tree before,after;
    axp_wire_tree_init(&before);
    const axp_wire_tree original=before;
    const axp_ui_result result=axp_wire_validate(
      &before,bytes,w.size,reported,&after);
    const int expected=(reported==(unsigned)(has_child+1) &&
      (!has_child || parent==1));
    ++cases;
    if ((result==AXP_UI_OK)!=expected)
      return fail(cases,result==AXP_UI_OK,expected);
    if(memcmp(&before,&original,sizeof(before))!=0)
      return fail(cases,1,0);
    if(expected) {
      ++accepted;
      if(!after.nodes[1].live ||
         after.live_count!=(unsigned)(has_child+1) ||
         after.nodes[1].children!=(unsigned)has_child ||
         (has_child && (!after.nodes[2].live || after.nodes[2].parent!=1)))
        return fail(cases,0,1);
    }
  }
  printf("WIRE_HOST_REFINEMENT_PASS cases=%lu accepted=%lu\n",cases,accepted);
  return 0;
}
