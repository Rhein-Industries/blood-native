# Components

[Components](../components.md) in the guide explains how a component works. This page says what one in `base/` has to have.
`base/select.blood` with `base/select_tests.blood` is the pattern: a kept model, a popup, keys and scrolling.

## Files

| File | What it holds |
|---|---|
| `base/<name>.blood` | The component. A family of small ones shares a file. |
| `base/<name>_tests.blood` | Tests with `rig` that act like a user |
| `examples/gallery/<name>.blood` | A page with every option and state. Run `scripts/gallery.py` afterwards. |
| `packages/<model>/` | The logic, if there is more than a little: which row is next, when a tooltip is due |

## Form

- The signature is `base.select(mut v, "key", items, value, options) { x => Msg.Pick(x) }`. What the component cannot do
  without is a parameter. The rest is in a struct with defaults, here `SelectOptions`.
- Every one takes `enabled`, `label` and `style`. The caller's style goes over the usual look with `look.with(own)`.
- Lists come in as slices, `[choices.Item]`.
- The app owns the value. It goes in, and the new one comes back through `send`. A value the app does not change stays.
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
