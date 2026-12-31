# Proposal: give the slider a range and a reported value

**Status: proposal. Nothing here is implemented.** Written by Claude (Claude Code).

## Problem

`AXP_NODE_SLIDER` carries one decimal integer as its text, and a press sends the
node's action to `update()`. Two things are missing:

- **A range.** An adapter can't place the thumb without a minimum and maximum.
- **The chosen value.** A press says the slider was touched, not where the user
  dragged it, so a guest can only step the value.

No platform adapter draws a slider yet, so changing its meaning now breaks no
app on screen.

## Proposed change

Both parts fit in the existing exports. No function is added to `axp_guest_v1`,
and the ABI stays at 1.0.

**Text** becomes three decimal integers separated by single spaces:
`value min max`, for example `42 0 100`. The host refuses the view unless
`min < max`, `min <= value <= max` and `max - min <= 1000000`.

**Action** becomes the first of a block of actions, one for each value. When the
user picks `v`, the host calls:

    update(state, action + (v - min))

A slider with action 1000 and range 0 to 100 owns actions 1000 to 1100, and the
guest reads the value as `action - 1000`. The host refuses the view if the
action is not positive or the block overflows an i64. As with buttons, the guest
must keep its own actions from overlapping.

## Host rules

- An adapter reports a value once, when the user lets go, not during the drag.
  Each keyboard step counts as one report.
- The adapter reports through a new runtime call,
  `axp_app_press_value(app, token, value)`. A plain `axp_app_press` on a slider
  is refused.
- The runtime checks the value against the slider's range when it queues the
  event and again before it calls the guest. If the range has changed and the
  value no longer fits, the event is dropped as stale.
- The guest owns the value. The control goes back to the guest's value until the
  guest answers, as the desktop switch does.

## Alternative: new exports in ABI 1.1

`node_min`, `node_max` and `update_value(state, action, value)` would be easier
to read and need no action blocks. But the runtime requires the guest's minor
version to match exactly and the guest glue links every export by name, so every
existing guest would have to be rebuilt. That cost isn't worth it for one
control. It may be once a control needs something an integer can't carry, such
as a text field.

## Work if accepted

1. `atto-xp-abi`: update the kind's comment, add the text parser and its tests.
2. `atto-xp-runtime`: add `axp_app_press_value`, both range checks and tests
   with hostile guests.
3. `atto-xp-desktop`: draw it with `NSSlider`, `GtkScale` and a Win32 trackbar.
4. Android and iOS, after they gain the switch.

## Questions to settle

- Is reporting only on release enough, or does an app need values during a drag?
- Is a limit of 1,000,000 steps acceptable?
