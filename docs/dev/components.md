# Components

[Components](../components.md) in the guide explains how a component works. This page says what one in `base/` has to have.
`base/select.blood` with `base/select_tests.blood` is the pattern: a kept model, a popup, keys and scrolling.

## Files

| File | What it holds |
|---|---|
| `base/<name>.blood` | The component. A family of small ones shares a file. |
| `base/<name>_tests.blood` | Tests with `rig` that act like a user |
| `examples/gallery/<name>.blood` | A page with every option and state. Run `scripts/gallery.py` afterwards. |
| `docs/elements/<name>.md` | Its page for app authors, linked from the index there: see [Writing docs](writing-docs.md). |
| `packages/<model>/` | The logic, if there is more than a little: which row is next, when a tooltip is due |

## Form

- The signature is like `base.select(mut v, "key", items, value, options) { x => Msg.Pick(x) }`. What the component cannot
  do without is a parameter: the data, the value or whether it is open, the message that closes it, in this order. The rest
  is in a struct with defaults, here `SelectOptions`, which comes last before the closure.
- Names are those of the table in [Components](../components.md#using-the-components-of-base). Do not add a second one for the same
  thing: it is `enabled` and never `disabled`, `title` for what shows and `label` for what is only heard.
- Every one takes `label` and `style`, and `enabled` if it does anything. The caller's style goes over the usual look with
  `look.with(own)`. A field also takes `size`, `invalid`, `hint` and `described_by`.
- Words that the component says by itself are options. One is `<what>_label`; many are a struct `ThingWords` in `words`.
- Lists come in as slices, `[choices.Item]`.
- Types that several packages need are in one: keys, modifiers and axes in `controls`, shortcuts in `keymap`, the side of a popup is
  `native.Side` and its alignment `placement.Align`, lengths around a box are `layout.Sides`.
- The app owns the value. It goes in, and the new one comes back through `send`. A value the app does not change stays.
- A large state is a `ThingState` that the app keeps. The component sends a `ThingStep`, and `ThingState.update(step)` returns a
  `ThingEvent` if something happened that the app may want to know.
- The rest the component keeps: take the model with `v.model(id)`, update it from the options, feed it the event, and put it
  back with `v.keep(id, .Model(...))`. Its type is a variant of `kept.Model`.
- Handle an event where you declare its node, with `v.take(id)` or `v.key_at(id)`. `draw` runs several times: nothing may
  depend on running once.
- `base/look.blood` has sizes, the focus ring and the look of what is disabled; `base/popup.blood` has popups and sheets.

## Behavior

- **Keyboard:** everything the pointer can do, with the keys that the
  [ARIA patterns](https://www.w3.org/WAI/ARIA/apg/patterns/) and nsh give it. Left and right swap when `v.is_rtl()`.
- **Focus:** a dialog takes `native.MODAL`, a popup with a field `native.TAKES_FOCUS`, a tooltip `native.PASSIVE`.
- **Screen readers:** a role, a name and the state for each part someone should meet. Hide decoration.
- **Touch:** if `v.env().touch`, targets are 44 points high, nothing depends on hovering, and lists open as sheets.
- **Colors** come from `v.colors()`, never from numbers. Look at both appearances.
- **Motion** stands still with `v.env().reduced_motion`. Times are `v.env().now`.
- **Long lists** declare only what is in view. 100,000 rows must not be slow.
- **Odd input:** no items, the same item twice, very long texts, a window 300 points wide.

## Look at it

Tests do not see. Build the gallery and use the page with mouse and keyboard, in light and dark:

```sh
blood build gallery.main -o /tmp/gallery
/tmp/gallery select
```

GTK takes the dark appearance from its settings. Start a second configuration for it:

```sh
mkdir -p /tmp/dark/gtk-4.0
printf '[Settings]\ngtk-application-prefer-dark-theme=1\n' > /tmp/dark/gtk-4.0/settings.ini
XDG_CONFIG_HOME=/tmp/dark /tmp/gallery select
```
