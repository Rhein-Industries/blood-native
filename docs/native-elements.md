# Views of the platform's own

Some views only the platform can make: a map, a camera, a web page, or a widget that you have already. Such a view is an
**element** in the app: a node like any other, with a place in the layout and a look around it, whose inside is written in C or
Objective-C for each platform.

So far the GTK host alone shows elements. Every other host leaves the box empty.

## In the app

`v.element` declares one by its name and says how it is set. The platform's side hears what is set at the start, and after that
only what is another than before.

```blood
pub struct State { pub zoom: f64 = 10.0, pub lat: f64 = 52.5, pub lng: f64 = 13.4 }
@derive(Copy) pub enum Msg { Moved { lat: f64, lng: f64 }, Home }

/// A map. Returns where the user moved it.
pub fn map(mut v: native.View<Msg>, key: str, lat: f64, lng: f64, zoom: f64, move s: style.Style) -> Option<(f64, f64)> {
    let e = native.element("acme/map").number("lat", lat).number("lng", lng).number("zoom", zoom)
    let id = v.element(key, move e, move s, label: "Map", focusable: true)
    let .Some(d) = v.told_by(id, "moved") else { return .None }
    .Some((d.number("lat") ?? lat, d.number("lng") ?? lng))
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    if map(mut v, "map", s.lat, s.lng, s.zoom, style.new().flex(1.0).rounded(12.0).clip()) is .Some((lat, lng)) { v.send(.Moved { lat, lng }) }
    v.button("home", "Home", .Home)
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg {
        .Moved { lat, lng } => { s.lat = lat; s.lng = lng }
        // Something to do once, which is no attribute.
        .Home => cx.tell(["map"], "fly_to", native.data().with("lat", .Number(52.5)).with("lng", .Number(13.4)))
    }
}
```

A function around the element, such as `map` here, gives its attributes and events their types. Whoever calls it cannot misspell
one.

- An element is as large as its style says. What that leaves open is the size that the element tells of itself.
- `label` is what a screen reader calls it. With `focusable: true` Tab goes into it, through what is in it and on to what is behind it.
- Attributes are numbers, texts, flags, colors, bytes, lists, and names with values: see `native.Value`.
- One may be another in every frame. `v.animate()` asks for the next frame, and only what moves is sent.

## On the platform's side

A class has a function that makes the view and one that sets an attribute. `desktop/host/bn_element.h` says what else there can be:
commands, where the view is and whether it shows, the focus, and the end. This is a badge for GTK:

```c
#include "bn_element.h"
#include <gtk/gtk.h>

static void on_click(GtkWidget *w, gpointer e) {
    (void)w;
    BnTell t = bn_tell("pressed");
    bn_tell_number(&t, "times", 1);
    bn_element_tell(e, t);
}

static void *make(BnElement *e) {
    GtkWidget *b = gtk_button_new();
    g_signal_connect(b, "clicked", G_CALLBACK(on_click), e);
    return b;
}

static void set(BnElement *e, const char *name, BnValue v) {
    if (strcmp(name, "text")) return;
    char *text = bn_element_string(v);
    gtk_button_set_label(GTK_BUTTON(bn_element_view(e)), text);
    free(text);
}

static const BnElementClass badge = {.name = "acme/badge", .make = make, .set = set};
void acme_add_badge(void) { bn_add_element(&badge); }
```

The C file belongs to the package of the library, which lists it in the `c_sources` of its manifest. The app adds the class before it
runs:

```text
pub extern service Badges { fn add() = "acme_add_badge" }

pub fn main() -> u8 {
    provide { desktop.Host, Badges } {
        Badges.add()
        desktop.run<State, Msg>("Badges", 400.0, 300.0, State {}, draw, on)
    }
}
```

If nobody added a class of that name, the box stays empty and the program says so once on its standard error.

## In tests

A test has no platform. `rig` puts a stand-in where the element would be: it keeps what is set and told, and a test
speaks for it. `knows` says what the element can do. A test with an app that says more than that ends with what is wrong.

```blood
impl rig.App<Msg> for State {
    fn draw(s: State, mut v: native.View<Msg>) { draw(s, mut v) }
    fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) { on(mut s, move msg, mut cx) }
}

test "the app follows the map" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<State, Msg>(State {}, native.Env { width: 400.0, height: 300.0 })
        r.knows(rig.ElementKind { name: "acme/map", attrs: [("lat", .Number(0.0)), ("lng", .Number(0.0)), ("zoom", .Number(0.0))], commands: ["fly_to"], events: ["moved"] })
        r.element_tells(["map"], "moved", native.data().with("lat", .Number(48.1)).with("lng", .Number(11.6)))
        assert r.element(["map"]).attrs.number("lat") == .Some(48.1)
    }
}
```
