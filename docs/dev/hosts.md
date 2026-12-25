# Hosts

A host shows the tree with a platform's own views and reports what the user does. `desktop/host/gtk.c` and the files
beside it are the reference: another host does the same things and sends the same events in the same order.

## The interface

- `desktop/host/native_host.h` has the C functions, with what each one promises.
- `desktop/host/bn_wire.h` has the buffer: every operation, property, flag and event, and a decoder for C. The end of the
  file says what a host has to take care of.
- `native/wire.blood` writes the buffer. If you change one side, change the other and raise the version in both.
- `desktop/host/bn_element.h` is for [views that an app or a library makes](../native-elements.md). `element.c` beside it does what is the
  same on all hosts, and the end of the header says what is left for a host.
- `packages/hostwire` reads with the C header what `native/wire.blood` writes, and says it in words for its tests. Add to them what you
  add to the wire.
- `desktop/package.blood` lists the C files, headers and libraries for each system.

A buffer comes from our own core, but treat it as foreign: check every length, and ignore a node you do not know.

## Rules that are easy to break

- A change that came from the app is not an event. Setting a text must not report that the text changed.
- A view that is gone sends nothing more, even if its number is used again.
- The user may be faster than the app. A field that was changed since the last event keeps its text.
- Never touch a field while an input method composes in it.
- Transitions run in the host. The core sends the end state only. What else moves (`v.enter`, `v.bind`, layouts) comes as a change for each
  frame, or, if the host says `can motion`, once as lines over time: the end of `bn_wire.h` says what to do with those, and
  `BN_KNOWS_MOTION` gives you a player in C.
- Release what belongs to a view when it goes. `checks/host.sh` measures memory over 10,000 updates.

## Checks

| Command | What it does | Needs |
|---|---|---|
| `scripts/check.sh` | builds `checks.main` and compares real widgets with the core, for 400 random trees and each kind of event | GTK 4, a display or Xvfb |
| `checks/host.sh` | drives the GTK host from C with broken buffers and its window with a real mouse, keyboard and drags, under the address and undefined-behavior sanitizers | Clang, GTK 4, D-Bus, Openbox, Xvfb |
| `checks/window.sh` | presses the window's keys on a real app | Openbox, xdotool, xprop, Xvfb |
| `checks/wayland.sh` | moves, sizes and enlarges a window on Wayland, with a mouse that the compositor takes for a real one; `checks/host.sh` runs it where it can | labwc, wl-clipboard, D-Bus |
| `scripts/check-gnustep.sh` | runs the checks of the AppKit host on Linux, against GNUstep; `--types` checks the parts that only a Mac compiles | see the top of the script |
| `scripts/check-uikit.sh` | runs the UIKit host on Linux with the services of the system, against an imitation of UIKit; `--types` only checks its types | see the top of the script |
| `scripts/first-mac.sh` | everything on a Mac, and a list of what to look at by hand | a Mac |
| `scripts/win32-check/run.sh` | builds the Win32 host with MinGW-w64 and runs it under Wine | see the top of the script |
| `web/checks/check.sh` | drives an app in Chromium | Node with Playwright |
| `mobile/checks/run.sh` | drives an app from C the way a phone does | Clang |
| `mobile/android/checks/run.sh` | drives the Android host against Android's code on a desktop computer, through Robolectric | a JDK 17, Maven |
| `checks/access.py` | uses the task list as a screen reader does, through AT-SPI, then with real keys | D-Bus, AT-SPI, xdotool |

A new host passes the same checks before it counts as working. Say plainly what has only been compiled, what ran
on a stand-in such as GNUstep or Wine, and what ran on the real system.

## Adding one

1. Decide who owns the event loop. If the app can wait for events, implement `native_host.h` and add your files to
   `desktop/package.blood`. If the system calls you, as on phones and in browsers, drive a `native.Session` yourself: `handle` for each
   signal, then carry out what it returns, then `catch_up`. `desktop/run.blood` shows the order.
2. Start with boxes, texts and presses, and run the checks early.
3. Add a row to the table in the [README](../../README.md#what-works-where) and a job to `.github/workflows/`.
