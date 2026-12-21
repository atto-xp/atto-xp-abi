#include "../include/attoxp_wire_v1.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t buf[ATTOXP_UI_MAX_BYTES];
static const uint8_t *T(const char *s) { return (const uint8_t *)s; }

static void test_utf8(void) {
  assert(axp_wire_valid_text(T("Count: 42"), 9));
  assert(axp_wire_valid_text(T("Z\xC3\xA4hler \xF0\x9F\x8E\x89"), 12));
  assert(axp_wire_valid_text(T(""), 0));
  assert(!axp_wire_valid_text(T("a\0b"), 3));            /* NUL */
  assert(!axp_wire_valid_text(T("\xC0\x80"), 2));        /* overlong NUL */
  assert(!axp_wire_valid_text(T("\xE0\x80\x80"), 3));    /* overlong */
  assert(!axp_wire_valid_text(T("\xED\xA0\x80"), 3));    /* surrogate */
  assert(!axp_wire_valid_text(T("\xF4\x90\x80\x80"), 4)); /* > U+10FFFF */
  assert(!axp_wire_valid_text(T("\xE2\x82"), 2));        /* truncated */
  assert(!axp_wire_valid_text(T("\x80"), 1));            /* bare continuation */
}

static void test_valid_tree_and_round_trip(void) {
  axp_wire_tree before, after;
  axp_wire_tree_init(&before);
  axp_wire_writer w;
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(&w, AXP_NODE_TEXT, 2, 1, 0, T("hi"), 2);
  axp_wire_write_create(&w, AXP_NODE_BUTTON, 3, 1, 7, T("+"), 1);
  assert(!w.overflowed && w.op_count == 3);
  assert(axp_wire_validate(&before, buf, w.size, w.op_count, &after) == AXP_UI_OK);
  assert(after.live_count == 3 && after.nodes[1].children == 2);
  assert(before.live_count == 0); /* never mutates the input */

  axp_wire_cursor c;
  axp_wire_cursor_init(&c, buf, w.size);
  axp_wire_op op;
  assert(axp_wire_next(&c, &op) == 1 && op.code == AXP_WIRE_CREATE && op.id == 1);
  assert(axp_wire_next(&c, &op) == 1 && op.text_len == 2 && !memcmp(op.text, "hi", 2));
  assert(axp_wire_next(&c, &op) == 1 && op.action == 7 && op.kind == AXP_NODE_BUTTON);
  assert(axp_wire_next(&c, &op) == 0);

  /* Update and leaf-first removal against the committed tree. */
  axp_wire_tree next;
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_set_text(&w, 2, T("bye"), 3);
  axp_wire_write_set_action(&w, 3, -9);
  axp_wire_write_remove(&w, 3);
  assert(axp_wire_validate(&after, buf, w.size, w.op_count, &next) == AXP_UI_OK);
  assert(next.live_count == 2 && !next.nodes[3].live && next.nodes[1].children == 1);
}

static void test_switch_and_slider(void) {
  /* SWITCH and SLIDER are additive interactive kinds: they carry text and an
   * action like BUTTON, and SET_TEXT/SET_ACTION apply to them the same way. */
  axp_wire_tree before, after;
  axp_wire_tree_init(&before);
  axp_wire_writer w;
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(&w, AXP_NODE_SWITCH, 2, 1, 11, T("0"), 1);
  axp_wire_write_create(&w, AXP_NODE_SLIDER, 3, 1, 12, T("42"), 2);
  assert(!w.overflowed && w.op_count == 3);
  assert(axp_wire_validate(&before, buf, w.size, w.op_count, &after) == AXP_UI_OK);
  assert(after.live_count == 3);
  assert(after.nodes[2].kind == AXP_NODE_SWITCH && after.nodes[2].action == 11);
  assert(after.nodes[3].kind == AXP_NODE_SLIDER && after.nodes[3].action == 12);

  /* Text and action updates apply to the new kinds exactly as to BUTTON. */
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_set_text(&w, 2, T("1"), 1);
  axp_wire_write_set_action(&w, 3, -5);
  axp_wire_tree next;
  assert(axp_wire_validate(&after, buf, w.size, w.op_count, &next) == AXP_UI_OK);
  assert(next.live_count == 3 && next.nodes[3].action == -5);

  /* Text is optional for the new kinds, like every other kind. */
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(&w, AXP_NODE_SLIDER, 2, 1, 0, NULL, 0);
  assert(axp_wire_validate(&before, buf, w.size, w.op_count, &after) == AXP_UI_OK);
}

/* Each builder produces a batch that must be rejected as a whole. */
typedef void (*build_fn)(axp_wire_writer *);
static void b_dup(axp_wire_writer *w) {
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
}
static void b_no_root(axp_wire_writer *w) { axp_wire_write_create(w, AXP_NODE_COLUMN, 2, 0, 0, NULL, 0); }
static void b_root_parented(axp_wire_writer *w) { axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 1, 0, NULL, 0); }
static void b_dangling(axp_wire_writer *w) {
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(w, AXP_NODE_TEXT, 2, 9, 0, NULL, 0);
}
static void b_leaf_parent(axp_wire_writer *w) {
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(w, AXP_NODE_TEXT, 2, 1, 0, NULL, 0);
  axp_wire_write_create(w, AXP_NODE_TEXT, 3, 2, 0, NULL, 0);
}
static void b_kind(axp_wire_writer *w) { axp_wire_write_create(w, 99, 1, 0, 0, NULL, 0); }
static void b_id_high(axp_wire_writer *w) { axp_wire_write_create(w, AXP_NODE_COLUMN, AXP_UI_MAX_NODES + 1, 0, 0, NULL, 0); }
static void b_id_zero(axp_wire_writer *w) { axp_wire_write_create(w, AXP_NODE_COLUMN, 0, 0, 0, NULL, 0); }
static void b_action_on_text(axp_wire_writer *w) {
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(w, AXP_NODE_TEXT, 2, 1, 5, NULL, 0);
}
static void b_text_on_column(axp_wire_writer *w) { axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, T("x"), 1); }
static void b_bad_utf8(axp_wire_writer *w) {
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(w, AXP_NODE_TEXT, 2, 1, 0, T("\xC0\x80"), 2);
}
static void b_remove_parent_first(axp_wire_writer *w) {
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(w, AXP_NODE_COLUMN, 2, 1, 0, NULL, 0);
  axp_wire_write_create(w, AXP_NODE_TEXT, 3, 2, 0, NULL, 0);
  axp_wire_write_remove(w, 2);
}
static void b_remove_all(axp_wire_writer *w) {
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_remove(w, 1);
}
static void b_update_missing(axp_wire_writer *w) {
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_set_text(w, 5, T("x"), 1);
}
static void b_set_action_on_column(axp_wire_writer *w) {
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_set_action(w, 1, 3);
}

static void test_rejections(void) {
  const build_fn cases[] = {b_dup, b_no_root, b_root_parented, b_dangling,
    b_leaf_parent, b_kind, b_id_high, b_id_zero, b_action_on_text,
    b_text_on_column, b_bad_utf8, b_remove_parent_first, b_remove_all,
    b_update_missing, b_set_action_on_column};
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
    axp_wire_tree before, after;
    axp_wire_tree_init(&before);
    axp_wire_writer w;
    axp_wire_writer_init(&w, buf, sizeof buf);
    cases[i](&w);
    assert(!w.overflowed);
    assert(axp_wire_validate(&before, buf, w.size, w.op_count, &after) != AXP_UI_OK);
  }
}

static void test_counts_and_quota(void) {
  axp_wire_tree before, after;
  axp_wire_tree_init(&before);
  axp_wire_writer w;
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  /* Under- and over-reported operation counts, and oversized input. */
  assert(axp_wire_validate(&before, buf, w.size, 2, &after) == AXP_UI_BAD_ARGUMENT);
  assert(axp_wire_validate(&before, buf, w.size, 0, &after) == AXP_UI_QUOTA);
  assert(axp_wire_validate(&before, buf, w.size, ATTOXP_UI_MAX_OPS + 1, &after) == AXP_UI_QUOTA);
  assert(axp_wire_validate(&before, buf, ATTOXP_UI_MAX_BYTES + 1u, 1, &after) == AXP_UI_BAD_ARGUMENT);
  /* Truncating anywhere inside the op is malformed, never a short read. */
  for (size_t cut = 1; cut < w.size; ++cut)
    assert(axp_wire_validate(&before, buf, cut, 1, &after) != AXP_UI_OK);
  /* Oversized text is a quota failure rather than a parse failure. */
  static uint8_t text[AXP_UI_MAX_TEXT_BYTES + 1];
  memset(text, 'a', sizeof text);
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(&w, AXP_NODE_TEXT, 2, 1, 0, text, sizeof text);
  assert(axp_wire_validate(&before, buf, w.size, w.op_count, &after) == AXP_UI_QUOTA);
  /* The writer reports overflow rather than writing past its buffer. */
  uint8_t tiny[10];
  axp_wire_writer_init(&w, tiny, sizeof tiny);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  assert(w.overflowed);
}

/* Deterministic byte-flip fuzz: hostile bytes must never crash the decoder or
 * leave a valid-looking tree with a broken invariant. Run under ASan/UBSan. */
static void test_mutation_fuzz(void) {
  axp_wire_writer w;
  static uint8_t seed[1024], input[1024];
  axp_wire_writer_init(&w, seed, sizeof seed);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(&w, AXP_NODE_TEXT, 2, 1, 0, T("Count: 42"), 9);
  axp_wire_write_create(&w, AXP_NODE_BUTTON, 3, 1, 1, T("+"), 1);
  axp_wire_write_create(&w, AXP_NODE_SWITCH, 4, 1, 2, T("0"), 1);
  axp_wire_write_create(&w, AXP_NODE_SLIDER, 5, 1, 3, T("10"), 2);
  axp_wire_write_set_text(&w, 2, T("Count: 43"), 9);
  axp_wire_write_set_action(&w, 3, 2);
  axp_wire_write_remove(&w, 3);
  uint32_t rng = 0x9E3779B9u, accepted = 0;
  for (int round = 0; round < 200000; ++round) {
    memcpy(input, seed, w.size);
    for (int flips = 1 + (int)(rng % 4); flips > 0; --flips) {
      rng = rng * 1664525u + 1013904223u;
      input[(rng >> 8) % w.size] = (uint8_t)(rng >> 24);
    }
    rng = rng * 1664525u + 1013904223u;
    const size_t size = 1 + (rng >> 8) % w.size;
    axp_wire_tree before, after;
    axp_wire_tree_init(&before);
    if (axp_wire_validate(&before, input, size, 1 + (rng >> 20) % 8, &after) == AXP_UI_OK) {
      accepted++;
      uint32_t live = 0;
      for (uint32_t i = 1; i <= AXP_UI_MAX_NODES; ++i) {
        if (!after.nodes[i].live) continue;
        live++;
        const uint32_t parent = after.nodes[i].parent;
        assert(parent <= AXP_UI_MAX_NODES);
        if (parent) assert(after.nodes[parent].live);
      }
      assert(live == after.live_count && after.nodes[1].live);
    }
  }
  printf("wire fuzz: 200000 mutated batches, %u still valid and invariant-clean\n", accepted);
}

int main(void) {
  test_utf8();
  test_valid_tree_and_round_trip();
  test_switch_and_slider();
  test_rejections();
  test_counts_and_quota();
  test_mutation_fuzz();
  puts("wire v1 tests: PASS");
  return 0;
}
