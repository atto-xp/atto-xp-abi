# Text field

Written by Claude (Claude Code). **Status: built in this repository,
in the runtime and in the adapters for macOS, Linux, Windows, iOS and Android. The
`greeting` app in atto-xp-examples uses it from Atto.**

A text field (`AXP_NODE_FIELD = 7`) lets the user type one line of text. The host
keeps the text and the guest's state stays one i64. No export is added, so the ABI
stays at 1.0 and existing guests don't need rebuilding.

## The host keeps the text

A switch or slider goes back to the guest's value until the guest answers. Doing
that to a text field on every keystroke would move the cursor and break
autocorrect and input methods, such as those for Japanese and Chinese. So the host
never rewrites a field because the user typed in it.

The guest can do three things with the text:

1. set it (see [Node text](#node-text));
2. read it, one byte at a time, through `update` (see [Actions](#actions));
3. show it in a label (see [Showing the text](#showing-the-text)).

## Node text

Three parts separated by newlines: `label`, `revision`, `contents`. For example:

    Your name\n0\n

- **Label:** the field's accessible name, and its placeholder where the platform
  has one. It can't be empty.
- **Revision:** a decimal integer from 0 up, in its shortest form.
- **Contents:** text the guest wants in the field. Usually empty.

The host replaces the field's text with `contents` when the field first appears
and whenever the revision changes. Otherwise it ignores `contents`. To clear a
field after Send, the guest changes the revision. The guest isn't told about text
it set itself.

Label and contents are valid UTF-8 with no control characters or line separators.
Contents are at most 256 bytes (`AXP_UI_MAX_FIELD_BYTES`). The usual 512-byte limit
covers the whole node text. The host refuses a view that breaks these rules.

C hosts use `axp_wire_parse_field` for the node text and `axp_wire_valid_line` for
text the user typed.

## Actions

The field's action `A` is the first of a block of 259. It must be at least 1, and
the block must fit in an i64. It also identifies the field: the host refuses a view
where two fields' blocks overlap. Other nodes may use a field's actions, so a Send
button can have the action `A + 258` and do the same as Enter.

When the text changes, the host sends the whole new text, then renders once:

| Call | Meaning |
| --- | --- |
| `update(state, A)` | New text starts |
| `update(state, A + 1 + b)` | One byte `b`, 1 to 255, in order |
| `update(state, A + 257)` | New text ends |
| `update(state, A + 258)` | The user pressed Enter |

A guest folds the bytes into its state, for example to count them, read a number,
or check for an `@`. A guest that only shows the text returns `state` unchanged.

Changing a field's action makes it a different field, so the host rebuilds the node.
On the wire, `SET_ACTION` on a field is refused.

## Showing the text

In a text node (`AXP_NODE_TEXT`), `node_text_byte` may return `-A`. The host puts
the current text of field `A` there. "Hi " followed by the name is a text of
length 4:

    72, 105, 32, -1000

- Each insert counts as 256 bytes towards the 512-byte limit, whatever the user has
  typed. A view that is too long therefore fails in development, and typing can
  never stop the app.
- The host reads all fields before it fills in inserts, so a label is right in the
  same commit that clears the field.
- The host refuses an insert for a field that has never been shown, and a negative
  byte in any other kind of node. Hosts already refuse every negative byte today.

The wire carries the finished label, so adapters draw it like any other text.

## How long text is kept

The host keeps each field's text until the app closes, even when the field is off
screen. A later screen can show it, and the field gets it back if it returns with
the same revision. An app can use at most 16 different fields
(`AXP_UI_MAX_FIELDS`).

## Runtime rules

- New call, UI thread only:
  `axp_app_edit(app, token, revision, text, len)`. It queues the edit. Enter uses
  the existing `axp_app_press`.
- Edits and presses run in the order they were queued. If the last queued event is
  an edit of the same field, the new text replaces it, so fast typing can't fill
  the queue. A guest may therefore not see every keystroke.
- An edit whose revision is out of date is dropped as stale. The guest has already
  replaced that text.
- If the queue is full, the adapter keeps the text on screen and sends it again
  after the next commit.
- An edit that doesn't change the text does nothing.
- `axp_app_field(app, token)` returns a number that names the field and stays the same
  when its node is rebuilt.

## Adapter rules

- Report the text after every change the user makes. It may include a word that
  isn't finished in an input method; a later report replaces it.
- Before any press is sent, finish composing and report the field's text. A button
  must never act on old text.
- Enter that belongs to an input method is not a submit.
- Replace the text only when the revision changes, and don't report that change.
- Turn pasted line breaks into spaces. Cut text that is too long at a whole
  character, but not while the user is composing.
- Adding or removing a node before the field rebuilds it. If one commit removes the
  focused field and creates it again, keep the same native control, so that the focus,
  the cursor, the keyboard and an unfinished word stay. `axp_app_field` tells whether
  it is the same field.
- On iOS and Android, keep the focused field visible above the keyboard.
- Never write field text to a log.

| Platform | Control |
| --- | --- |
| macOS | `NSTextField` |
| iOS | `UITextField` |
| Linux | `GtkEntry` |
| Windows | `EDIT` |
| Android | `EditText` |

## Limits

- **Not for passwords.** They need masking, no inserts and cleared memory, so they
  should be a separate node kind.
- **No lists of typed text.** A to-do app needs more state than one i64. Text
  fields don't solve that.
- One line only. No selection, keyboard type or autofill hints.

## Alternatives

- **Let the guest call the host** (`axp_host_text_byte(field, pos)`). This is easier
  to read in Atto, but the LLVM compiler accepts only one approved `extern` symbol
  today, `atto_add_i64`. It would also make view functions depend on more than
  `state`. It can be added later without changing this design.
- **New guest exports (ABI 1.1).** Every guest would need rebuilding, and the text
  still wouldn't fit in the state.
- **Send text only on Enter or when focus leaves.** Simpler, but a button couldn't
  become available as the user types.

## What was tried

A small guest written in Atto, with a field, a greeting and a Clear button, was
compiled with two existing `oreslang-llvmc` builds and run against a C model of the
rules above under the address and undefined-behaviour sanitizers. Typing, Japanese
text, emptying the field, clearing twice in a row and a 256-byte text all worked.
The `extern` alternative was refused by both compilers. The model has no queue,
threads or real text fields.

The runtime tests cover the queue and threads. A shared smoke test types into the real
control on each platform, and gives the same trace on all five. No real Japanese or
Chinese input method has been tried yet.

## Order of work

1. This repository: node kind, parser, validation and tests.
2. `atto-xp-runtime`: text store, `axp_app_edit`, inserts, and a smoke step that
   types.
3. `atto-xp-desktop`: macOS first, then Linux and Windows.
4. `atto-xp-ios` and `atto-xp-android`.
5. `atto-xp-ui` and an example app.
