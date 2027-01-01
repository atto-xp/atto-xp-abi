# Apps as Atto processes

Written by Claude (Claude Code). **Status: proposal. Nothing here is built yet,
except the trials under [What was tried](#what-was-tried).**

Today an app's whole state is one integer, and it gives its text to the host one
byte at a time. That is enough for a counter, but not for a to-do list. This
proposal makes an app an ordinary Atto process. It has a `main` and as many actors
as it needs, with text, several state fields and lists.

## Screens and actors

An app can have several screens or views. Each one has a **screen-actor**: the actor
that gets its button presses and typing, and says what it shows.

```
To-do app (one Atto process)
├── main             starts the actors
├── TodoScreen       screen-actor of the to-do list
├── SettingsScreen   screen-actor of the settings
└── Importer         adds items from elsewhere; has no screen
```

- Any other actor can change a screen by sending its screen-actor a message. Only
  the screen-actor draws, so two actors can't overwrite each other's updates.
- Screens have separate state. One slow screen-actor doesn't hold up the others.
- The app decides how to divide itself: a part of a screen can be a view with a
  screen-actor of its own.

## What an app looks like

This is the main part of a to-do app. `Event`, `Node`, `show` and `open_screen` come
from a small Atto library, here called `atto.xp`.

```
define inverted class Item as
  pub let String title;
  pub let bool ticked;
  pub constructor(String title) { self.title = title; self.ticked = false; }
end

define class Loaded as
  pub val String title;
end

// The screen-actor of the to-do list.
define actor TodoScreen receives Event | Loaded as
  state {
    let String draft = "";
    let InvertedArray<Item> items = new InvertedArray<Item>();
  }

  init(): void { open_screen("To-do"); }

  receive(ActorMail<Event | Loaded> mail): void using state.read, state.write {
    self.handle_state(critical-write |s| -> {
      do match mail.value over
        on is Loaded as val loaded -> { s.items.push(new Item(loaded.title)); }
        on is Event as val event -> {
          do match event over
            on Typed { name, text } -> { set s.draft <- text; }
            on Pressed { name, row } -> {
              if name == "add" do s.items.push(new Item(s.draft)); set s.draft <- ""; fi
              if name == "done" do set s.items[row].ticked <- !s.items[row].ticked; fi
            }
            on Entered { name } -> { }
            on Started -> { }
          end
        }
      end
    });

    val Array<Node> nodes = new Array<Node>();
    self.handle_state(critical-read |s| -> {
      nodes.add(Node.Field { name: "draft", label: "New task", text: s.draft });
      nodes.add(Node.Button { name: "add", row: 0, label: "Add" });
      let int row = 0;
      for (const item of s.items) {
        nodes.add(Node.Row { size: 2 });
        nodes.add(Node.Text { text: item.title });
        nodes.add(Node.Button { name: "done", row: row, label: item.ticked ? "Undo" : "Done" });
        row++;
      }
    });
    show(nodes);
  }
end

define actor SettingsScreen receives Event as
  init(): void { open_screen("Settings"); }

  receive(ActorMail<Event> mail): void {
    val Array<Node> nodes = new Array<Node>();
    nodes.add(Node.Button { name: "clear", row: 0, label: "Clear the list" });
    show(nodes);
  }
end

// Has no screen. It changes the list by messaging the screen-actor.
define actor Importer as
  val ActorRef<TodoScreen> list;
  init(ActorRef<TodoScreen> list): void using state.write {
    self.handle_state(critical-write |s| -> { set s.list <- list; });
  }
  receive(ActorMail<String> mail): void using state.read {
    val String title = mail.value;
    val list = self.handle_state(critical-read |s| -> { return s.list; });
    list.send(new Loaded(title));
  }
end

pub susp fnc main(): int {
  val list = await spawn TodoScreen() under workers;
  val settings = await spawn SettingsScreen() under workers;
  val importer = await spawn Importer(list) under workers;
  return 0;
}
```

The current compiler refuses one thing in it: a list in actor state can't hold
text. With numbers in place of the text, and stand-ins for the library, it passes the
compiler's checks.

## How it works

1. The platform app starts the Atto process, which runs `main`. The process keeps
   running after `main` returns, until the platform closes it. The actors run on
   background threads, and the platform keeps its main thread.
2. A screen-actor calls `open_screen` when it starts. `main` can start it, and so can
   any other actor later on.
3. The user presses a button or types. The host sends an `Event` to the screen-actor
   of that screen.
4. The screen-actor changes its state and calls `show` with its whole screen as a
   list. The host knows which actor called, so an actor can only draw its own screen.
5. The host checks that list, compares it with the screen and changes only what
   differs.

The platform adapters keep their interface: they still create, change and remove
nodes. The host still treats everything from the app as untrusted, and checks the
sizes, the node kinds and that text is valid UTF-8.

**Typing.** The screen now arrives a moment after the event, so an answer to "a"
may arrive when the field already says "ab". Each `show` therefore says which event
it answers, and the host ignores a field's text if the user has typed since. The
host still never rewrites an unfinished Japanese or Chinese word.

**Failures.** If a screen-actor fails while handling an event, the host shows the
error state it shows today, on that screen.

## What has to change

| Where | Change |
| --- | --- |
| Language and compilers | Lists in actor state may hold `String`. The spec doesn't cover this yet, so it needs a spec proposal. LLVM and Cranelift first, which share a runtime, then the other compilers. |
| atto-source.llvm runtime | Start, send and stop functions for use inside another app. They must not change the app's signal handling or end its process. SQLite only when a program uses it. |
| atto-source.llvm runtime, Android | Replace five system calls or constants that Android doesn't have, in two files. |
| atto-xp-abi, atto-xp-runtime | A second app interface beside the current one: open a screen, send events to its screen-actor, get its list of nodes. |
| atto-xp-examples | The `atto.xp` library and the to-do app, with its tests. |
| Platform repositories | Link the actor runtime. |

Existing apps keep working on the current interface.

**Text in state lists.** The current rule isn't a language decision: the session that
wrote it says the support is just missing. The actor has to own the text of each
row, undo it when an event fails, and free it when a row is replaced or removed.
Otherwise a to-do list that runs for days keeps growing. That session is willing to
build it, after atto-source.llvm #2907, which changes the same code.

## What was tried

With atto-source.llvm `1588750360c8`, on 2027-01-01:

| Trial | Result |
| --- | --- |
| Actor with text, a list of ticks and typed events, on macOS | Runs, 780 KB program |
| The same program in the iPhone simulator (iOS 26.5) | Runs, 690 KB, no runtime changes |
| 20,000 events, each rebuilding a 41-node screen, on macOS | About 26 µs of processor time each, memory flat at 6.8 MB |
| An earlier version of the example, with one actor and `int title`, on macOS | Runs |
| The example above, with numbers for text and stand-ins for the library | Passes the compiler's checks; not run |
| Runtime files for Android | 19 of 22 compile. Two need the changes above, and one needs SQLite. |
| Compiler output | Accepted by Apple's clang 21 and the Android NDK's clang 19 |
| Ordinary objects in a long-running `main` instead of an actor | Failed somewhere between 500 and 20,000 rounds |

Not tried: several screens in one app, running on Android, on a physical phone, or
inside a real app.

## Limits

- **Windows.** The actor runtime is written for macOS and Linux: its scheduler uses
  system calls that Windows doesn't have. Windows needs a port of its own, and I
  haven't estimated it.
- **Size.** An actor has at most 64 MiB, and the first change to a list in an event
  copies that list, 8 bytes per row and changed column. That is fine for thousands
  of rows. Bigger apps should use several actors.
- **Hot upgrade.** An actor with a list in its state can't change its state layout
  while running yet. Shipped phone apps don't load new code anyway.
- **Saving.** State is lost when the app is closed, as today. Saving comes later.

## Steps

1. Spec proposal and compiler: text in state lists.
2. Runtime: start, send and stop, and the Android changes.
3. The second app interface, the `atto.xp` library and the to-do app, on macOS and
   Linux.
4. iPhone and Android.
5. Windows.

Steps 1 and 2 don't depend on each other. Each step is its own pull request, with
tests.

## Decided

On 2027-01-01 the owner decided that an app is an Atto process and can have several
actors. It can also have several screens or views, each with its own actor. The name
**screen-actor** is the owner's too.

## Still to decide

1. **Does Windows come last?** Recommended: yes. Until then the to-do app runs on
   the other four platforms, and the current apps keep running on all five. The
   alternative is a second, smaller actor runtime just for AttoXP, which could
   slowly start to behave differently from the real one.
2. **How does an app know which button was pressed?** Recommended: by a name and a
   row number, as in the example. It works with today's compiler, but a misspelled
   name is only noticed when the app runs. Typed messages for each button can come
   later.
3. **Who moves between screens?** Recommended: the app opens and closes screens, and
   the platform shows them in its usual way, such as a stack with a back button on a
   phone and windows on a desktop. Views side by side can come after that.
