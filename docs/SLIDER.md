# Slider

Written by Claude (Claude Code).

A slider (`AXP_NODE_SLIDER`) has a range, and it tells the guest which value the
user picked. Both use the exports every guest already has, so the ABI stays at
1.0 and existing guests don't need rebuilding.

## Text: value and range

The text is three decimal integers separated by single spaces: `value min max`,
for example `42 0 100`. `axp_wire_parse_slider` reads it. The host refuses the
whole view unless:

- `min < max` and `min <= value <= max`;
- `max - min` is at most 1,000,000 (`AXP_UI_MAX_SLIDER_STEPS`);
- each number is in its shortest form: no `+`, leading zeros or `-0`.

## Action: one per value

The slider's action is the first of a block, with one action for each value.
When the user picks `v`, the host calls:

    update(state, action + (v - min))

A slider with action 1000 and range `0 100` owns actions 1000 to 1100. The guest
reads the value as `action - 1000`. The guest must keep its other actions out of
the block; the host doesn't check that.

The host refuses the view if the action is negative or the block doesn't fit in
an i64. An action of 0 makes the slider read-only.

## Host rules

- Report a value once, when the user lets go, not during the drag. Each keyboard
  step counts as one report.
- Check the value against the range when the event is queued, and again just
  before calling the guest. Drop it as stale if it no longer fits.
- The guest owns the value. Put the control back to the guest's value until the
  guest answers.

## Why not new exports

ABI 1.1 could add `node_min`, `node_max` and `update_value`. That would be easier
to read, but the runtime requires an exact minor version and the guest glue links
every export by name, so every existing guest would have to be rebuilt. It may be
worth it once a control needs something an integer can't carry, such as a text
field.
