# Repository map

| Folder | What is in it |
|---|---|
| `native/` | The core: tree, events, keys, layout pass, comparison, the buffer for the hosts |
| `desktop/` | Runs an app in a window. The hosts in C are in `desktop/host/`. |
| `base/` | Components |
| `app/` | What an app knows about itself on every platform: its settings from `app.toml` and the files it ships |
| `console/` | Runs an app in a terminal |
| `mobile/` | Runs an app where the system owns the loop. The host for iOS is in `mobile/ios/`; `mobile/android/` is a package of its own. |
| `web/` | Runs an app in a browser, as a page of HTML elements |
| `system/` | What an app asks of the desktop around its window: dialogs, notifications, a tray icon |
| `testing/` | Uses an app without a window as a person would, for tests |
| `work/` | Jobs on other threads, files, programs, values that load |
| `net/` | Requests, WebSockets and TCP. The hosts in C are in `net/host/`, checks with servers in `net/checks/`. |
| `packages/` | Models and other packages without platform code, listed below |
| `examples/` | `examples/counter`, `examples/tasks`, `examples/foldersizes`, `examples/languages`, `examples/notebook` for the browser, `examples/webreader`, and `examples/gallery` with a page for each component |
| `checks/` | A program that drives real widgets, checks of the GTK host in C, and measurements of speed and memory |
| `docs/` | These pages. `docs/samples/` is written from them by a script. |
| `scripts/` | Checks and generators |

## The core, file by file

| File | What it does |
|---|---|
| `native/view.blood` | `View`: what `draw` calls. Containers, widgets, events, what components keep |
| `native/node.blood` | `Node` and everything a node can have: content, wishes for events, accessibility |
| `native/event.blood` | Events, the surroundings (`Env`), commands and `Cx` |
| `native/scene.blood` | One update: route the event, call `on`, draw, lay out, compare, move the focus |
| `native/diff.blood` | Compares two trees |
| `native/memory.blood` | What stays between updates: hover, focus, scroll positions, sizes, the state of components |
| `native/keys.blood` | Shortcuts, keymaps and actions |
| `native/wire.blood`, `native/signal.blood` | The buffer to the host, and events from it |
| `native/app.blood` | `Session`: an app between two events, with its timers |
| `native/life.blood` | Start, closing, the end, and going on after a mistake |
| `native/moments.blood` | Timers, changed values, nodes that come and go, ends of transitions |
| `native/surroundings.blood` | What a host tells about the system, and what the app sets in its place |
| `native/speech.blood` | The language that the app speaks, and its formats |
| `native/parts.blood` | Modules, state and values of components, calls to a component |
| `native/zoom.blood`, `native/ask.blood`, `native/back.blood` | Text size and zoom; appearance, announcements, haptics and more; going back |
| `native/post.blood` | Messages from and to code outside the window |

## Scripts

| Script | What it does |
|---|---|
| `scripts/check.sh` | Everything, or the parts you name: docs, types, lint, tests, real widgets, screen readers, the network, the hosts, phones and browsers |
| `scripts/check-gnustep.sh` | The checks of the AppKit host on Linux, with GNUstep in place of AppKit |
| `scripts/check-uikit.sh` | The checks of the UIKit host on Linux, with an imitation of UIKit from `mobile/ios/checks` |
| `scripts/first-mac.sh` | The first run of the AppKit host on a Mac, with a list of what to look at |
| `scripts/test.py` | All tests, in parts that need less memory |
| `scripts/docs.py` | Writes the samples of the docs into `docs/samples/`, checks links, names and commands in the text and the pages of the components, and fills in the table below |
| `scripts/docs_test.py` | Tests these checks |
| `scripts/gallery.py` | Writes `examples/gallery/main.blood` from the pages next to it; `--check` compares |
| `scripts/icons.py` | Writes the icons from Lucide's SVG files |
| `scripts/style-with.py` | Writes `packages/style/with.blood` from the fields of the style structs |

Files that a script wrote say so in their first line. Change the source and run the script again.

## Packages

<!-- packages -->

| Package | What it is |
|---|---|
| `packages/animate` | Easing, springs, decay, keyframes and style transitions as plain state stepped in ms |
| `packages/appdata` | App services that are mostly data: stored values, folders, links, file types, and what an app and its host say to each other about dialogs, notifications, the clipboard, media and drags |
| `packages/cli` | The tool to start, run, test and ship apps made with `native` |
| `packages/bundler` | Turns a built program into something people can install, on macOS, Linux and Windows |
| `packages/charts` | The charts of `plot` in an app: the theme's colors, what a chart keeps from one update to the next, moves to new data, charts from plain lists, and the words for a screen reader |
| `packages/choices` | Choosing from options with the keyboard, the pointer or a query |
| `packages/codeedit` | A code editor as a model on top of `editing`: finding and replacing, marks that follow the text, a history of selections, hovers, and a log of the changes for whatever keeps up with the text; what it shows, as numbers and pieces of text: wrapped and folded rows, colors, a gutter, scrolling; and what pops up in it: completion, snippets, signatures and hover cards |
| `packages/controls` | What the models of all controls share |
| `packages/css` | Reads CSS values (colors, lengths, gradients, shadows, transforms, fonts, transitions) and applies `property: value` lists to a typed `style.Style` |
| `packages/dates` | Calendars, date and time pickers, segment fields, and dates written in 19 languages |
| `packages/diffview` | The model of a diff viewer |
| `packages/dnd` | Drag and drop inside a window as a model without drawing: what is dragged, how a press becomes a drag, where a dragged thing would go in a list, and which target a key goes to |
| `packages/docks` | Areas of panels in tabs that split, move, dock to the sides and are saved |
| `packages/draw` | What a canvas paints, as a list of operations that every host can replay |
| `packages/editing` | Text fields and code editors as models: a rope, selections, undo, movement, commands, keys, languages and input-method text |
| `packages/hostwire` | Reads what `native` writes for a host with the C header that hosts read it with, and says it in words |
| `packages/i18n` | Translations with plurals, and numbers, dates, lists and units written in the user's language |
| `packages/icons` | Lucide's icons as shapes to draw, so they look the same on every platform |
| `packages/images` | Images and icons: natural size, fitting, loading, caching, animation timing, SVG and an icon set |
| `packages/kept` | The state that components keep between updates, as one type the view can hold |
| `packages/keymap` | Keyboard shortcuts |
| `packages/layout` | Flexbox, grid and block layout over a flat tree |
| `packages/lists` | Long lists |
| `packages/markup` | Rich text to display |
| `packages/menus` | Menus, context menus, menu bars and trays as plain data and state machines |
| `packages/numbers` | Models of number fields, sliders, one-time codes, page lists, progress and avatars |
| `packages/panes` | Resizable panel groups, side panels sized by their edge, and split views |
| `packages/pickers` | Models of color, emoji and file pickers |
| `packages/placement` | Where popups go, how they stack and what closes them |
| `packages/plot` | Charts drawn into `draw.Drawing`: scales, axes, lines, areas, bars, rules, dots, cells, pies, radars, sankeys, treemaps, legends, and the row under the pointer |
| `packages/prose` | A rich text document to write in |
| `packages/prose_markup` | Markdown and HTML as documents to edit with `prose` |
| `packages/richtext` | The core of a rich text editor: schemas, document trees, steps, transactions, selections and history, with commands, tables, input rules, links and suggestions on top, and reading and writing HTML, Markdown, JSON and text |
| `packages/rig` | An app without a platform, for unit tests of components |
| `packages/rows` | Choosing from a long list |
| `packages/scrolling` | Scroll offsets and how they move, snapping, nested scrollers, anchors and scroll bars |
| `packages/shell` | Programs on pseudo-terminals that run beside an app, on Linux and macOS |
| `packages/structure` | Models that show and hide content |
| `packages/style` | Colors and typed styles, shared by the UI, the components and the hosts |
| `packages/surfaces` | Dialogs, sheets, alerts and toasts as plain state and geometry |
| `packages/tables` | A data table's model: columns, sorting, selection, scrolling, editing and copying, without drawing |
| `packages/tailwind` | Turns Tailwind CSS classes, such as `flex items-center gap-2 bg-primary/90 hover:bg-primary`, into a typed `style.Style`, by the state, the window and the theme of the moment |
| `packages/termview` | The model of a terminal view |
| `packages/texts` | Turns the translation files of an app into Blood code that the compiler checks, and finds their gaps |
| `packages/textview` | What a text view knows besides drawing: a document's texts with their marks, the selection across them, and what an update leaves as it was |
| `packages/theme` | Design tokens with a light and a dark value, themes in shadcn's format, Tailwind's scales, and the ready-made look of the base controls |
| `packages/updater` | Signed self-updates for packaged apps: feeds, downloads, patches, installation, the prompt |

<!-- end of packages -->
