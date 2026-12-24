# State and messages

An app is one value, its state, and two functions. `draw` declares the view for the state. `on` changes the
state for a message. This page explains how they work together, and the few rules that follow from it.

```blood
pub struct Note { pub id: u64, pub text: str, pub done: bool = false }

pub struct State {
    pub notes: Vec<Note> = []
    pub next_id: u64 = 1
    pub draft: str = ""
}

pub enum Msg { Draft(str), Add, Done(u64, bool), Remove(u64) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0).gap(12.0)) { mut v =>
        v.text("left", "${open_notes(s)} to do")
        v.field("draft", native.Field { text: s.draft.clone(), hint: "What needs doing?" }, style.new()) { move t => Msg.Draft(move t) }
        v.on_submit("draft", .Add)
        for n in s.notes {
            v.row("note-${n.id}", style.new().gap(8.0).items(.Center)) { mut v =>
                v.checkbox("done", n.text, n.done) { on => Msg.Done(n.id, on) }
                v.button("remove", "Remove", .Remove(n.id))
            }
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Draft(text) => s.draft = move text
        .Add => {
            if s.draft.trim().is_empty() { return }
            s.notes.push(Note { id: s.next_id, text: s.draft.trim() })
            s.next_id += 1
            s.draft = ""
            cx.focus(["page", "draft"])
        }
        .Done(id, on) => for i in 0..s.notes.len() { if s.notes[i].id == id { s.notes[i].done = on } }
        .Remove(id) => s.notes.retain { n => n.id != id }
    }
}

fn open_notes(s: State) -> u64 {
    let n: u64 = 0
    for note in s.notes { if !note.done { n += 1 } }
    n
}
```

## State

Keep in the state what the app would have to know after a restart, and what decides on the view: the notes, the
draft, the open page, the chosen row. Leave out what follows from something else. The number of open notes is a
function here, so it cannot go stale.

You do not have to store what only a component cares about, such as which menu row is highlighted or how far a
panel has slid open. Components keep that themselves ([Components](components.md#state-a-component-keeps)).

A plain struct is enough: there are no signals and nothing to subscribe to. Change a field in `on`, and the next
`draw` sees it.

## Messages

A message says what happened. It is an enum, so `match` in `on` covers every case and the compiler tells you about
a forgotten one.

- Widgets without a value take the message itself: `v.button("add", "Add", .Add)`.
- Widgets with a value take a closure that makes one from it: `{ on => Msg.Done(n.id, on) }`.

**The state decides, not the widget.** When the user ticks a box, the box sends a message. If `on` leaves the state
as it was, the box goes back. That is how you turn down an edit, limit a text or ask before something is deleted.

`on` also gets `cx`, which asks the platform for things. They happen after the new view is on screen:

| Call | What it does |
|---|---|
| `cx.focus(path)`, `cx.reveal(path)`, `cx.select(path, from, to)` | focuses, shows or selects in the node at a path of keys |
| `cx.after(ms, msg)` | sends a message later ([Background work](background-work.md)) |
| `cx.title(text)`, `cx.resize(w, h)`, `cx.fullscreen(on)` | the window |
| `cx.copy_text(text)`, `cx.open_url(url)` | the clipboard, the browser |
| `cx.quit()` | ends the app |

`blood map --sig native` lists all of them.

### Messages without a press

An app also has to know when it starts, when a value has changed, or when it is about to end. `draw` says what it wants to
hear, like everything else:

| Call | When the message comes |
|---|---|
| `v.on_start(msg)` | once, before the first picture |
| `v.on_appear(msg)`, `v.on_gone(msg)` | when the container that they are in comes and goes |
| `v.on_change(key, value, msg)` | when `value` is another one than in the last drawing |
| `v.on_env_change { env => msg }` | when the window's size, light or dark or the like changed |
| `v.on_close { why => msg }` | when the user closes the window or quits. The app goes on until you say `cx.quit()` |
| `v.on_quit(msg)` | when the app is about to end, as the last moment to save |

Declare `on_close` only while there is a reason to ask, and the window closes at once otherwise:

<!-- blood: new closing -->
```blood
@derive(Copy) pub struct State { pub unsaved: bool = true, pub asks: bool = false }

@derive(Copy) pub enum Msg { Asked, Discard, Stay }

pub fn draw(s: State, mut v: native.View<Msg>) {
    if s.unsaved { v.on_close { _why => Msg.Asked } }
    v.view("page", style.new().fill().pad(16.0).gap(8.0)) { mut v =>
        if s.asks {
            v.text("question", "Close without saving?")
            v.button("discard", "Discard", .Discard)
            v.button("stay", "Go back", .Stay)
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg {
        .Asked => s.asks = true
        .Discard => cx.quit()
        .Stay => {
            s.asks = false
            cx.stay()
        }
    }
}
```

On Linux, the close button and Ctrl+Q ask the app. `SIGTERM`, which a logout sends, still ends it at once and without a
word.

## From an event to the screen

1. The platform reports an event: a press on the node `done`.
2. `draw` runs **with the event on its way**. The checkbox that the event belongs to sends its message. Nothing
   from this run is shown.
3. `on` runs once for each message.
4. `draw` runs again, now for the new state.
5. The library compares the new tree with the last one and changes only the native views that differ.

This is why no closure has to be stored: step 2 finds it again each time.

### Drawing twice

`draw` runs at least twice for an event that sends something. It can run more often, for example when a component
asks how large a text is. So:

- Declare, and do nothing else. No counting, no logging, no files. `s` cannot be changed, and `draw` has no `needs`,
  so the compiler catches most of this.
- Do not rely on how often it runs. Take the time from `v.env().now`, which stays the same during an update.
- Keep it quick. Compute something expensive in `on` and store the result.

What the user sees is always the last run, so nothing flickers.

## Keys and identity

The first argument of every node is its key. Together, the keys from the window down to a node are its path, and the
path is its identity:

<!-- blood: in test "a path names a node" -->
```blood
assert native.id(["page", "note-3", "done"]) != native.id(["page", "note-4", "done"])
```

As long as the path stays the same, the native view stays, too. It keeps the focus, the text cursor, the scroll
position and a running transition, and so does the state a component keeps for it. A new path means a new view.

- **In a list, make the key from the item's id**, never from its position: `"note-${n.id}"`. With positions, removing
  the first row would hand its focus and its open menu to the second.
- Siblings need different keys. If two share one, both are shown and work, but `cx.focus` and the like reach only
  the first, and what is kept for the others goes by their order.
- The same key in different containers is fine: every row has its own `"done"`.
- To start a view afresh, change its key: with `"form-${s.form_number}"`, each new number drops the focus and all that
  the form's components kept.
- Wrapping a node in another container changes its path. It is made anew once.

## Larger apps

Give each part of the app its own state, messages, `draw` and `on`, and hold them in the parent:

<!-- blood: new parts -->
```blood
pub struct Profile { pub name: str = "" }
pub enum ProfileMsg { Name(str) }

pub fn draw_profile(p: Profile, mut v: native.View<Msg>) {
    v.field("name", native.Field { text: p.name.clone(), hint: "Name" }, style.new()) { move t => Msg.Profile(.Name(move t)) }
}

pub fn on_profile(mut p: Profile, move msg: ProfileMsg) {
    match move msg { .Name(text) => p.name = move text }
}

@derive(Copy) pub enum Page { Home, Profile }
pub struct State { pub page: Page = .Home, pub profile: Profile = Profile {} }
pub enum Msg { Open(Page), Profile(ProfileMsg) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0)) { mut v =>
        match s.page {
            .Home => v.button("profile", "Profile", .Open(.Profile))
            .Profile => draw_profile(s.profile, mut v)
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Open(page) => s.page = page
        .Profile(m) => on_profile(mut s.profile, move m)
    }
}
```

The part's view is a `native.View<Msg>` of the whole app, and it wraps its messages: `Msg.Profile(.Name(...))`.
`examples/gallery` holds more than fifty pages together this way.

A part that several apps share, or that is there twice, should not know the app around it. Write it with messages, a
`native.View` and a `native.Cx` of its own, like an app. `v.part` draws it and `cx.pass` hands it its messages; the comment at
the top of `native/parts.blood` shows both.

Hand down what several parts need as a parameter. The theme's colors are in the view already: `v.colors()`, set
for everything below with `v.use_colors(...)`.

## If you know signals

| Elsewhere | Here |
|---|---|
| a signal | a field of the state |
| `computed`, a memo | a function of the state |
| an effect | the line in `on` that changes the value |
| a resource | a `work.Load` in the state ([Loading a value](background-work.md#loading-a-value)) |
| a context | a parameter |
| an error boundary | none: a mistake such as reading past the end of a list ends the app, so expected failures belong in the state |
| cleanup when a component goes | nothing: state kept for a node goes with the node |

A signal updates only what reads it. Here the whole tree is declared again and compared. That costs little for a
window of a few thousand nodes. For long lists, `base.list` and `base.data_table` declare only the rows in view.
