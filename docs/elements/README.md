# The components of `base`

One page for each component: a sample, the options, the messages, the keys, what a screen reader meets and how it
differs from nsh. [Components](../components.md) says what they have in common and how to write your own.

`blood run gallery.main` in this repository shows them in a window. The last column names the gallery's code, which is
the place to copy from.

## Basics

| Component | What it is | In the gallery |
|---|---|---|
| [Button](button.md) | A button that the app draws | `examples/gallery/button.blood` |
| [Link](link.md) | Text that leads somewhere | `examples/gallery/link.blood` |
| [Badge](badge.md) | A word or a number in a capsule | `examples/gallery/badge.blood` |
| [Avatar](avatar.md) | A person's picture or initials | `examples/gallery/avatar.blood` |
| [Label and keys](label.md) | The name of a control, and keys drawn as keys | `examples/gallery/label.blood` |
| [Divider](divider.md) | A line between things | `examples/gallery/card.blood` |
| [Card](card.md) | A raised box, a separator and a box of a fixed shape | `examples/gallery/card.blood` |
| [Alert](alert.md) | A message on the page, and an empty state | `examples/gallery/alert.blood` |
| [Stat](stat.md) | One number with how it changed | `examples/gallery/description_list.blood` |
| [Progress](progress.md) | A bar, a ring and a meter | `examples/gallery/progress.blood` |
| [Loading](loading.md) | A spinner and a skeleton | `examples/gallery/loading.blood` |

## Choosing

| Component | What it is | In the gallery |
|---|---|---|
| [Checkbox](checkbox.md) | A box to tick, and a group of them | `examples/gallery/checkbox.blood` |
| [Radio](radio.md) | One of a few choices | `examples/gallery/radio.blood` |
| [Switch](switch.md) | On or off | `examples/gallery/switch.blood` |
| [Toggle](toggle.md) | A button that stays pressed, and groups of them | `examples/gallery/toggle.blood` |
| [Slider](slider.md) | A number, or a range, along a track | `examples/gallery/slider.blood` |
| [Select](select.md) | One value from a list | `examples/gallery/select.blood` |
| [Combobox](combobox.md) | A list that narrows as you type | `examples/gallery/combobox.blood` |
| [Color picker](color-picker.md) | A color, chosen or typed | `examples/gallery/color_picker.blood` |
| [Emoji picker](emoji-picker.md) | An emoji, searched and chosen | `examples/gallery/emoji_picker.blood` |

## Typing

| Component | What it is | In the gallery |
|---|---|---|
| [Input and text area](text-input.md) | One line of text, or several | `examples/gallery/input.blood` |
| [Number input](number-input.md) | A number, typed or stepped | `examples/gallery/number_input.blood` |
| [OTP input](otp-input.md) | A one-time code in cells | `examples/gallery/otp_input.blood` |
| [Field](field.md) | The title, help and error of the inputs | `examples/gallery/input.blood` |
| [Shortcut input](shortcut-input.md) | Records a keyboard shortcut | `examples/gallery/shortcuts.blood` |

## Dates

| Component | What it is | In the gallery |
|---|---|---|
| [Calendar](calendar.md) | Picks a day, several days or a range | `examples/gallery/calendar.blood` |
| [Date picker](date-picker.md) | A date field with a calendar | `examples/gallery/date_picker.blood` |
| [Time field](time-field.md) | A time or a date, part by part | `examples/gallery/time_field.blood` |

## Layout

| Component | What it is | In the gallery |
|---|---|---|
| [Accordion](accordion.md) | Sections that open one under another | `examples/gallery/accordion.blood` |
| [Collapsible](collapsible.md) | One part that opens and closes | `examples/gallery/collapsible.blood` |
| [Scroll area](scroll-area.md) | A box that scrolls | `examples/gallery/scroll_area.blood` |
| [Resizable](resizable.md) | Panels with handles between them | `examples/gallery/resizable.blood` |
| [Split view](split-view.md) | Sidebar, content and detail | `examples/gallery/split_view.blood` |
| [Dock](dock.md) | Panels in tabs that the user arranges | `examples/gallery/dock.blood` |
| [Safe area](safe-area.md) | Keeps clear of notches and keyboards | `examples/gallery/safe_area.blood` |
| [Title bar](title-bar.md) | Your own row at the top of the window | `examples/gallery/title_bar.blood` |
| [Status line](status-line.md) | The line at the bottom of the window | `examples/gallery/status_line.blood` |

## Navigation

| Component | What it is | In the gallery |
|---|---|---|
| [Tabs](tabs.md) | Tabs, their panels, and tabs of documents | `examples/gallery/tabs.blood` |
| [Sidebar](sidebar.md) | The places of an app, in groups | `examples/gallery/sidebar.blood` |
| [Nav stack](nav-stack.md) | Pages over each other, with a way back | `examples/gallery/nav_stack.blood` |
| [Bottom bar](bottom-bar.md) | The main places at the bottom of a phone | `examples/gallery/bottom_bar.blood` |
| [Breadcrumb](breadcrumb.md) | The way back up | `examples/gallery/breadcrumb.blood` |
| [Pagination](pagination.md) | Page numbers, and the foot of a table | `examples/gallery/pagination.blood` |
| [Toolbar](toolbar.md) | Tools that are one stop of Tab | `examples/gallery/toolbar.blood` |
| [Menu](menu.md) | A menu on a button or anything else | `examples/gallery/menu.blood` |
| [Menu bar](menu-bar.md) | The app's menus in the window | `examples/gallery/menu_bar.blood` |
| [Command](command.md) | Search over commands, and a command palette | `examples/gallery/command.blood` |
| [Shortcuts](shortcuts.md) | The app's keys: table, list, sheet and settings | `examples/gallery/shortcuts.blood` |

## Overlays

| Component | What it is | In the gallery |
|---|---|---|
| [Dialog](dialog.md) | A box that has to be dealt with | `examples/gallery/dialog.blood` |
| [Alert dialog](alert-dialog.md) | A question with its answers | `examples/gallery/alert_dialog.blood` |
| [Sheet and drawer](sheet.md) | A panel from an edge, and a drawer | `examples/gallery/sheet.blood` |
| [Popover](popover.md) | A panel beside its button | `examples/gallery/popover.blood` |
| [Hover card](hover-card.md) | A preview under the pointer | `examples/gallery/hover_card.blood` |
| [Tooltip](tooltip.md) | A short hint | `examples/gallery/tooltip.blood` |
| [Toast](toast.md) | Short messages that go away | `examples/gallery/toast.blood` |
| [Context menu](context-menu.md) | A menu on the secondary button | `examples/gallery/context_menu.blood` |

## Data and charts

| Component | What it is | In the gallery |
|---|---|---|
| [List](list.md) | Any number of rows | `examples/gallery/list.blood` |
| [Table](table.md) | A few rows that you write out | `examples/gallery/table.blood` |
| [Data table](data-table.md) | Many rows and columns, sorted and selected | `examples/gallery/data_table.blood` |
| [Tree](tree.md) | Items that hold items | `examples/gallery/tree.blood` |
| [Description list](description-list.md) | Names with their values | `examples/gallery/description_list.blood` |
| [Carousel](carousel.md) | Slides, one place at a time | `examples/gallery/carousel.blood` |
| [Drag and drop](drag.md) | Drag and drop | `examples/gallery/drag.blood` |
| [Sortable](sortable.md) | A list that the user puts in order | `examples/gallery/drag.blood` |
| [Chart](chart.md) | Lines, bars, pies and more | `examples/gallery/charts.blood` |

## Documents

| Component | What it is | In the gallery |
|---|---|---|
| [Editor](editor.md) | A code editor | `examples/gallery/editor.blood` |
| [Rich editor](rich-editor.md) | A document to write in | `examples/gallery/rich_editor.blood` |
| [Text view](text-view.md) | Markdown and HTML | `examples/gallery/text_view.blood` |
| [Selectable text](selectable-text.md) | One selection across many texts | `examples/gallery/text_view.blood` |
| [Diff view](diff-view.md) | The changes between two texts | `examples/gallery/diff_view.blood` |
| [Terminal](terminal.md) | What a program writes, and what the user types to it | `examples/gallery/terminal.blood` |

## Desktop

| Component | What it is | In the gallery |
|---|---|---|
| [Updater prompt](updater-prompt.md) | Offers a new version of the app | `examples/gallery/updater_prompt.blood` |

`icon(mut v, key, icons.CHECK)` draws an icon. It has no page of its own.

## Platforms

`base` draws these components itself, from the same code everywhere. How far each host has been taken differs:

- **Linux, GTK 4:** the only native host that was used on its own system, with real widgets and input.
- **Terminals:** work on Linux. They were not run on a Mac or on Windows.
- **macOS and Windows:** written and never run on those systems.
- **iOS and Android:** written and never run on a phone.
- **Web:** checked in test browsers. Safari, the keyboards of phones and screen readers are untried.

[What works where](../../README.md#what-works-where) has the details. That a component is the same code everywhere does
not say that it was tried everywhere. The samples on these pages are compiled. They have no tests of their own; the
tests of the components are beside them in `base/`.
