# Architecture

You do not need this page to write an app. It helps when you wonder why something is as it is, or want to change the
library.

## The parts

```text
your app        state, draw, on
base            components, made of nodes
work            jobs on other threads, files, programs
native          the tree, events, keys, layout, the comparison    pure Blood, no platform code
desktop         runs an app in a window
system          asks the desktop: dialogs, notifications, a tray icon         answers on Linux only so far
host            real views: GTK 4, AppKit, Win32                  C, behind one small interface
```

In a terminal, `console` takes the place of `desktop` and the host, on a phone `mobile` does,
and in a browser `web`.

Around them, `packages/` holds about forty packages. Most are models: plain structs with functions, such as a list
that knows its rows in view, or an editor that knows its selection. They draw nothing and read no clock, so they are
tested without a window. `base` turns them into something to see.

## One update

1. **An event arrives.** The host packs it into bytes, `native/signal.blood` reads it, and `Scene.send` finds the node it
   belongs to.
2. **Messages.** `draw` runs with the event on its way, and nodes send messages. `on` changes the state for each.
3. **Declaring.** `draw` runs for the new state and fills a flat list of nodes, parents before children. The id of a node is
   a hash of its path of keys.
4. **Layout.** `packages/layout` computes a frame for every node: flexbox, grid and block layout. The host measures
   texts and controls, as only it knows the fonts. Sizes are remembered.
5. **Comparing.** `native/diff.blood` compares the list with the last one by id. The result is a short list of operations:
   create, remove, move, set this property.
6. **Showing.** `native/wire.blood` writes the operations into one buffer. The host reads it and changes its views in one go.
   Commands from `cx` follow in the same buffer.

If a component asked for a size that this layout changed, steps 3 to 5 run again before anything is shown.

The view, the state and the host live on one thread. The package `work` has more for slow jobs, which reach the app only
through messages. Between events the host sleeps, and an idle app uses no processor time. The host runs
scrolling, transitions and the text cursor by itself.

## The host

A host has about a dozen C functions, in `desktop/host/native_host.h`: open a window, apply a buffer, measure, wait for the
next event. `desktop/host/bn_wire.h` lists every operation and event of the buffer, with a decoder that C hosts share. The
buffer starts with a version, so a host that is too old says so instead of guessing.

A host keeps no state of the app. It reports what the user did, and the core decides what that means.

## Why it is not built like nsh

nsh runs a component once and lets signals update it. For that, closures have to live in the tree. In Blood, a closure is
only ever an argument. So the tree is declared again for each update, and handlers are found by running `draw` with the
event instead of being stored.

Some things follow from that:

- An app is a value and two functions. A test can run it, copy its state and compare it.
- State has one place. There is no question of who owns it or which reader was forgotten.
- An update costs time in proportion to the declared nodes, not to what changed. `checks/speed.blood` measures it, and
  long lists declare only the rows in view.
- Components keep their small state in the view, by node id.

What the library shares with nsh: the layout rules, the models of the components, their keyboard and screen reader
behavior, many constants, and the tests of all these. Files with ported code say so in their first line.

## See also

- [Repository map](dev/repository-map.md): where to find things
- [Hosts](dev/hosts.md): how to write one
