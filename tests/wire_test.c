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
   * action like BUTTON, and SET_TEXT/SET_ACTION apply to them. */
  axp_wire_tree before, after;
  axp_wire_tree_init(&before);
  axp_wire_writer w;
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(&w, AXP_NODE_SWITCH, 2, 1, 11, T("0"), 1);
  axp_wire_write_create(&w, AXP_NODE_SLIDER, 3, 1, 12, T("42 0 100"), 8);
  assert(!w.overflowed && w.op_count == 3);
  assert(axp_wire_validate(&before, buf, w.size, w.op_count, &after) == AXP_UI_OK);
  assert(after.live_count == 3);
  assert(after.nodes[2].kind == AXP_NODE_SWITCH && after.nodes[2].action == 11);
  assert(after.nodes[3].kind == AXP_NODE_SLIDER && after.nodes[3].action == 12);
  assert(after.nodes[3].slider.value == 42 && after.nodes[3].slider.min == 0 &&
         after.nodes[3].slider.max == 100);

  /* Text and action updates apply to both. */
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_set_text(&w, 2, T("1"), 1);
  axp_wire_write_set_action(&w, 3, 500);
  axp_wire_write_set_text(&w, 3, T("-7 -10 10"), 9);
  axp_wire_tree next;
  assert(axp_wire_validate(&after, buf, w.size, w.op_count, &next) == AXP_UI_OK);
  assert(next.live_count == 3 && next.nodes[3].action == 500);
  assert(next.nodes[3].slider.value == -7 && next.nodes[3].slider.min == -10 &&
         next.nodes[3].slider.max == 10);

}

static int parses(const char *text, int64_t value, int64_t min, int64_t max) {
  axp_wire_slider s = {-1, -1, -1};
  return axp_wire_parse_slider(T(text), strlen(text), &s) && s.value == value &&
         s.min == min && s.max == max;
}
static void test_slider_text(void) {
  assert(parses("42 0 100", 42, 0, 100));
  assert(parses("0 0 1", 0, 0, 1));
  assert(parses("-5 -10 -1", -5, -10, -1));
  assert(parses("0 -500000 500000", 0, -500000, 500000)); /* exactly the limit */
  assert(parses("9223372036854775807 9223372036854775806 9223372036854775807",
                INT64_MAX, INT64_MAX - 1, INT64_MAX));
  assert(parses("-9223372036854775808 -9223372036854775808 -9223372036854775807",
                INT64_MIN, INT64_MIN, INT64_MIN + 1));
  static const char *const bad[] = {
      "", " ", "42", "42 0", "42 0 ", "42 0 100 ", " 42 0 100", "42  0 100",
      "42 0 100 7", "42\t0 100", "42,0,100", "+42 0 100", "042 0 100", "-0 -1 1",
      "00 0 1", "- 0 1", "4x 0 100", "1.5 0 2", "0 0 0", "5 10 0", "-1 0 100",
      "101 0 100", "0 0 1000001", "0 -500001 500000",
      "0 -9223372036854775808 9223372036854775807", "9223372036854775808 0 1",
      "-9223372036854775809 -1 0", "0 0 18446744073709551617"};
  axp_wire_slider s = {7, 8, 9};
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
    assert(!axp_wire_parse_slider(T(bad[i]), strlen(bad[i]), &s));
  assert(s.value == 7 && s.min == 8 && s.max == 9); /* untouched on failure */
  assert(!axp_wire_parse_slider(NULL, 0, &s));
  assert(!axp_wire_parse_slider(T("0 0 1"), 5, NULL));
}

static axp_ui_result slider_with(int64_t action, const char *text) {
  axp_wire_tree before, after;
  axp_wire_tree_init(&before);
  axp_wire_writer w;
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(&w, AXP_NODE_SLIDER, 2, 1, action, T(text), (uint32_t)strlen(text));
  return axp_wire_validate(&before, buf, w.size, w.op_count, &after);
}
static void test_slider_actions(void) {
  assert(slider_with(0, "42 0 100") == AXP_UI_OK); /* read-only */
  assert(slider_with(1, "42 0 100") == AXP_UI_OK);
  assert(slider_with(INT64_MAX - 100, "42 0 100") == AXP_UI_OK);
  assert(slider_with(INT64_MAX - 99, "42 0 100") == AXP_UI_BAD_ARGUMENT);
  assert(slider_with(-1, "42 0 100") == AXP_UI_BAD_ARGUMENT);
  assert(slider_with(1, "") == AXP_UI_BAD_ARGUMENT);
  assert(slider_with(1, "42") == AXP_UI_BAD_ARGUMENT);

  /* A wider range can overflow an action that was fine. Changing both in one
   * batch is allowed, because the block is checked on the finished tree. */
  axp_wire_tree before, live, after;
  axp_wire_tree_init(&before);
  axp_wire_writer w;
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_create(&w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
  axp_wire_write_create(&w, AXP_NODE_SLIDER, 2, 1, INT64_MAX - 1, T("0 0 1"), 5);
  assert(axp_wire_validate(&before, buf, w.size, w.op_count, &live) == AXP_UI_OK);
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_set_text(&w, 2, T("0 0 2"), 5);
  assert(axp_wire_validate(&live, buf, w.size, w.op_count, &after) == AXP_UI_BAD_ARGUMENT);
  axp_wire_write_set_action(&w, 2, 1);
  assert(axp_wire_validate(&live, buf, w.size, w.op_count, &after) == AXP_UI_OK);
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_set_text(&w, 2, T("2"), 1);
  assert(axp_wire_validate(&live, buf, w.size, w.op_count, &after) == AXP_UI_BAD_ARGUMENT);
}

static int field_ok(const char *text, size_t len) {
  axp_wire_field f;
  return axp_wire_parse_field(T(text), len, &f);
}
static void test_field_text(void) {
  axp_wire_field f;
  const char *text = "Your name\n0\n";
  assert(axp_wire_parse_field(T(text), 12, &f));
  assert(f.label == T(text) && f.label_len == 9 && f.revision == 0 && f.contents_len == 0);
  text = "N\xC3\xA4me\n9223372036854775807\nAda \xE3\x81\x82";
  assert(axp_wire_parse_field(T(text), strlen(text), &f));
  assert(f.label_len == 5 && f.revision == INT64_MAX && f.contents_len == 7 &&
         !memcmp(f.contents, "Ada \xE3\x81\x82", 7));

  static const char *const bad[] = {
      "", "\n", "Name", "Name\n", "Name\n0", "\n0\n", "Name\n\n", "Name\n-1\n",
      "Name\n-0\n", "Name\n+1\n", "Name\n01\n", "Name\n 1\n", "Name\n1 \n",
      "Name\n9223372036854775808\n", "Name\n0\na\nb", "Name\n0\n\n",
      "Na\tme\n0\n", "Name\n0\na\tb", "Name\n0\na\rb", "Name\n0\n\x1F", "Name\n0\n\x7F",
      "Name\n0\n\xC2\x80", "Name\n0\n\xC2\x85", "Name\n0\n\xC2\x9F",
      "Name\n0\n\xE2\x80\xA8", "Name\n0\n\xE2\x80\xA9", "N\xE2\x80\xA8\n0\n",
      "Name\n0\n\xC0\x80", "Name\n0\n\xC2", "Name\n0\n\xE2\x80"};
  axp_wire_field kept = {T("k"), 1, 5, T("c"), 1};
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
    assert(!axp_wire_parse_field(T(bad[i]), strlen(bad[i]), &kept));
  assert(kept.label_len == 1 && kept.revision == 5 && kept.contents_len == 1);
  assert(!axp_wire_parse_field(NULL, 0, &kept));
  assert(!axp_wire_parse_field(T("N\n0\n"), 4, NULL));

  /* Neighbours of the refused ranges are ordinary text. */
  assert(field_ok("N\n0\n ~", 6) && field_ok("N\n0\n\xC2\xA0", 6));
  assert(field_ok("N\n0\n\xE2\x80\xA7", 7) && field_ok("N\n0\n\xE2\x80\xAA", 7));

  char longest[4 + AXP_UI_MAX_FIELD_BYTES + 1];
  memset(longest, 'a', sizeof longest);
  memcpy(longest, "N\n0\n", 4);
  assert(field_ok(longest, 4 + AXP_UI_MAX_FIELD_BYTES));
  assert(!field_ok(longest, 4 + AXP_UI_MAX_FIELD_BYTES + 1));
}

static void begin_fields(axp_wire_writer *w) {
  axp_wire_writer_init(w, buf, sizeof buf);
  axp_wire_write_create(w, AXP_NODE_COLUMN, 1, 0, 0, NULL, 0);
}
static void add_field(axp_wire_writer *w, uint32_t id, int64_t action) {
  axp_wire_write_create(w, AXP_NODE_FIELD, id, 1, action, T("Name\n3\nAda"), 10);
}
static axp_ui_result check(const axp_wire_tree *before, const axp_wire_writer *w,
                           axp_wire_tree *after) {
  assert(!w->overflowed);
  return axp_wire_validate(before, buf, w->size, w->op_count, after);
}
static axp_ui_result field_pair(int64_t first, int64_t second) {
  axp_wire_tree before, after;
  axp_wire_tree_init(&before);
  axp_wire_writer w;
  begin_fields(&w);
  add_field(&w, 2, first);
  add_field(&w, 3, second);
  return check(&before, &w, &after);
}
static void test_fields(void) {
  axp_wire_tree none, live, after;
  axp_wire_tree_init(&none);
  axp_wire_writer w;
  const int64_t last = INT64_MAX - (AXP_FIELD_ACTIONS - 1);

  /* The action must be positive and the whole block must fit in an i64. */
  const int64_t good[] = {1, 1000, last}, wrong[] = {0, -1, INT64_MIN, last + 1, INT64_MAX};
  for (size_t i = 0; i < 3; ++i) {
    begin_fields(&w);
    add_field(&w, 2, good[i]);
    assert(check(&none, &w, &live) == AXP_UI_OK);
    assert(live.nodes[2].field_revision == 3 && live.nodes[2].action == good[i]);
  }
  for (size_t i = 0; i < 5; ++i) {
    begin_fields(&w);
    add_field(&w, 2, wrong[i]);
    assert(check(&none, &w, &after) == AXP_UI_BAD_ARGUMENT);
  }

  /* Blocks may touch but not overlap, in either order. */
  assert(field_pair(1, 1) == AXP_UI_BAD_ARGUMENT);
  assert(field_pair(1, AXP_FIELD_ACTIONS) == AXP_UI_BAD_ARGUMENT);
  assert(field_pair(AXP_FIELD_ACTIONS, 1) == AXP_UI_BAD_ARGUMENT);
  assert(field_pair(1, 1 + AXP_FIELD_ACTIONS) == AXP_UI_OK);
  assert(field_pair(1 + AXP_FIELD_ACTIONS, 1) == AXP_UI_OK);
  assert(field_pair(1, last) == AXP_UI_OK);

  /* A button may do the same as Enter. */
  begin_fields(&w);
  add_field(&w, 2, 1000);
  axp_wire_write_create(&w, AXP_NODE_BUTTON, 3, 1, 1000 + AXP_FIELD_ENTER, T("Send"), 4);
  assert(check(&none, &w, &live) == AXP_UI_OK);

  /* New text is checked and its revision kept; a new action is refused. */
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_set_text(&w, 2, T("Name\n4\n"), 7);
  assert(check(&live, &w, &after) == AXP_UI_OK && after.nodes[2].field_revision == 4);
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_set_text(&w, 2, T("Name"), 4);
  assert(check(&live, &w, &after) == AXP_UI_BAD_ARGUMENT);
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_set_action(&w, 2, 5000);
  assert(check(&live, &w, &after) == AXP_UI_BAD_ARGUMENT);

  /* Replacing a field in one batch may reuse its actions: the finished tree
   * counts. The id is free again after REMOVE, with no old revision left. */
  axp_wire_writer_init(&w, buf, sizeof buf);
  axp_wire_write_remove(&w, 2);
  add_field(&w, 4, 1001);
  axp_wire_write_create(&w, AXP_NODE_TEXT, 2, 1, 0, T("x"), 1);
  assert(check(&live, &w, &after) == AXP_UI_OK);
  assert(after.nodes[2].field_revision == 0 && after.nodes[4].field_revision == 3);

  /* Sixteen fields fit; one more is over the quota. */
  begin_fields(&w);
  for (uint32_t i = 0; i < AXP_UI_MAX_FIELDS; ++i)
    add_field(&w, 2 + i, 1 + (int64_t)i * AXP_FIELD_ACTIONS);
  assert(check(&none, &w, &after) == AXP_UI_OK);
  add_field(&w, 2 + AXP_UI_MAX_FIELDS, 1 + (int64_t)AXP_UI_MAX_FIELDS * AXP_FIELD_ACTIONS);
  assert(check(&none, &w, &after) == AXP_UI_QUOTA);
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
  axp_wire_write_create(&w, AXP_NODE_SLIDER, 5, 1, 3, T("10 0 20"), 7);
  axp_wire_write_create(&w, AXP_NODE_FIELD, 6, 1, 4, T("Name\n1\nAda"), 10);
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
    if (axp_wire_validate(&before, input, size, 1 + (rng >> 20) % 9, &after) == AXP_UI_OK) {
      accepted++;
      uint32_t live = 0;
      for (uint32_t i = 1; i <= AXP_UI_MAX_NODES; ++i) {
        if (!after.nodes[i].live) continue;
        live++;
        const uint32_t parent = after.nodes[i].parent;
        assert(parent <= AXP_UI_MAX_NODES);
        if (parent) assert(after.nodes[parent].live);
        const axp_wire_slider *s = &after.nodes[i].slider;
        if (after.nodes[i].kind == AXP_NODE_SLIDER)
          assert(s->min < s->max && s->min <= s->value && s->value <= s->max);
        else
          assert(s->value == 0 && s->min == 0 && s->max == 0);
        if (after.nodes[i].kind == AXP_NODE_FIELD)
          assert(after.nodes[i].action > 0 && after.nodes[i].field_revision >= 0);
        else
          assert(after.nodes[i].field_revision == 0);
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
  test_slider_text();
  test_slider_actions();
  test_field_text();
  test_fields();
  test_rejections();
  test_counts_and_quota();
  test_mutation_fuzz();
  puts("wire v1 tests: PASS");
  return 0;
}
