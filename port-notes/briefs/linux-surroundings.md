# Findings for linux-surroundings

(No plan was written for this package, only these findings.)

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **A window on another workspace is still reported visible** (marginal, behaves differently). A window whose toplevel state is SUSPENDED (other workspace or fully covered on Wayland): nsh reports visible = false; ours reports visible = true, since only mapped and minimized are looked at. An app that pauses work while its window is hidden goes on.
  nsh: crates/nsh-platform-linux/src/window.rs:2105. Ours: system/host/linux_window.c:270.

- **Desktop surroundings, lifecycle, sleep, quit requests, logout and SIGTERM are not in the GTK host** (essential, missing). For example SIGTERM at shutdown: nsh runs the app's leave and quit handlers and writes storage; the read copy's host has no handler, no logind wake signal, accent color or screen-reader flag.
  nsh: crates/nsh-platform-linux/src/session.rs:1. Ours: desktop/host/gtk.c.

- **GTK: announce, move the reader, the app's own actions, live, current and popup are not carried out** (useful, missing). `cx.announce("saved")` is silent with Orca; nsh reads it.
  nsh: crates/nsh-platform-linux/src/access.rs:543 (focus) and 658 (announce). Ours: desktop/host/gtk.c:568-620 (no case for BN_OP_ANNOUNCE or BN_OP_READER_FOCUS; no GTK source sends BN_EV_ACTION or reads live).
