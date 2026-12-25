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
| `cx.press(path)` | presses the node, as the user would: opens a select, runs a button |
| `cx.after(ms, msg, key)`, `cx.stop(key)` | sends a message later ([Background work](background-work.md)) |
| `cx.call(path, name)` | has a component do what its documentation names, such as `"open"` and `"close"` of `base.select` |
| `cx.title(text)`, `cx.resize(w, h)`, `cx.fullscreen(on)` | the window |
| `cx.copy_text(text)`, `cx.open_url(url)` | the clipboard, the browser |
| `cx.quit()` | ends the app |

`blood map --sig native` lists them all.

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

## Testing it

State, `draw` and `on` need no window. `rig` runs them and does what a user would:

```blood
impl rig.App<Msg> for State {
    fn draw(s: Self, mut v: native.View<Msg>) { draw(s, mut v) }
    fn on(mut s: Self, move msg: Msg, mut cx: native.Cx<Msg>) { on(mut s, move msg, mut cx) }
}

test "a note is added, ticked off and removed" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<State, Msg>(State {})
        r.move_focus(native.id(["page", "draft"]))
        r.type("Buy milk\n")
        assert r.has_text("Buy milk") && r.has_text("1 to do")
        r.send(native.id(["page", "note-1", "done"]), .Toggle(true))
        assert r.has_text("0 to do")
        r.press(["page", "note-1", "remove"])
        assert !r.shows(["page", "note-1"])
    }
}
```

[Your first app](first-app.md#test-it) says where tests go, [Components](components.md#testing-one) what else the rig can do.

## Larger apps

Give each part of the app its own state, messages, `draw` and `on`, and hold them in the parent:

<!-- blood: new parts -->
```blood
pub struct Profile { pub name: str = "", pub saved: bool = false }
pub enum ProfileMsg { Name(str), Save }

pub fn draw_profile(p: Profile, mut v: native.View<ProfileMsg>) {
    v.field("name", native.Field { text: p.name.clone(), hint: "Name" }, style.new()) { move t => ProfileMsg.Name(move t) }
    v.button("save", if p.saved { "Saved" } else { "Save" }, .Save)
}

pub fn on_profile(mut p: Profile, move msg: ProfileMsg, mut cx: native.Cx<ProfileMsg>) {
    match move msg {
        .Name(text) => { p.name = move text; p.saved = false }
        .Save => { p.saved = true; cx.focus(["name"]) }
    }
}

pub struct State { pub profile: Profile = Profile {} }
pub enum Msg { Profile(ProfileMsg) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0)) { mut v =>
        v.part({ move m => Msg.Profile(move m) }) { mut v => draw_profile(s.profile, mut v) }
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Profile(m) => cx.pass(["page"], move m, { move m => Msg.Profile(move m) }) { move m, mut cx => on_profile(mut s.profile, move m, mut cx) }
    }
}
```

The part knows nothing of the app around it. `v.part` and `cx.pass` wrap its messages into one of the app's. The path given to
`cx.pass` is that of the container the part is declared in: from there on, `cx.focus(["name"])` counts, and the part's timers
have names of their own.

Hand down what several parts need as a parameter. What everything inside a container may ask for, such as a density, goes
down with `v.hand_down(name, value)`. The theme's colors are in the view already: `v.colors()`, set for everything below with
`v.use_colors(...)`.

## Start, change and end

These are declared in `draw` and send a message when their time has come:

| Call | When it sends |
|---|---|
| `v.on_start(msg)` | once, before the first picture: load what the app needs |
| `v.on_appear(msg)`, `v.on_gone(msg)` | when the container they are in comes and goes |
| `v.on_change(key, value, msg)` | when `value` is another one than in the last picture, whoever changed it |
| `v.on_close { why => msg }` | when the user closes the window, which then stays open. Declare it only while there is something to lose, and answer with `cx.quit()` or `cx.stay()`. |
| `v.on_quit(msg)` | when the app is about to end: the last moment to save |
| `v.on_env_change { env => msg }` | when the size of the window, light or dark or the like changed |

On Linux, the close button, Ctrl+Q, the end of the session and `SIGTERM` all ask the app; `why` tells them apart. A logout
waits for the answer where the desktop has GNOME's session manager or a portal. A second `SIGTERM` ends the app at once.

<!-- blood: new ending -->
```blood
pub struct Draft { pub text: str = "", pub saved: bool = true, pub asking: bool = false }
pub enum DraftMsg { Text(str), Ask, Discard, Keep }

pub fn draw_draft(s: Draft, mut v: native.View<DraftMsg>) {
    if !s.saved { v.on_close { _why => DraftMsg.Ask } }
    v.field("text", native.Field { text: s.text.clone(), multiline: true }, style.new().grow(1.0)) { move t => DraftMsg.Text(move t) }
    if s.asking {
        v.row("ask", style.new().gap(8.0)) { mut v =>
            v.text("question", "Close without saving?")
            v.button("discard", "Close", .Discard)
            v.button("keep", "Go on writing", .Keep)
        }
    }
}

pub fn on_draft(mut s: Draft, move msg: DraftMsg, mut cx: native.Cx<DraftMsg>) {
    match move msg {
        .Text(text) => { s.text = move text; s.saved = false }
        .Ask => s.asking = true
        .Discard => cx.quit()
        .Keep => { s.asking = false; cx.stay() }
    }
}
```

## If you know signals

| Elsewhere | Here |
|---|---|
| a signal | a field of the state |
| `computed`, a memo | a function of the state |
| a linked signal | set both fields in `on`: the options, and the choice that goes with them |
| `batch`, `untracked` | nothing: one message is one update, and reading a field subscribes to nothing |
| an effect | the line in `on` that changes the value, or `v.on_change` |
| a resource | a `work.Load` in the state ([Loading a value](background-work.md#loading-a-value)) |
| a context | a parameter, or `v.hand_down` |
| an error boundary | none: a mistake such as reading past the end of a list ends the app, so expected failures belong in the state |
| cleanup when a component goes | nothing: state kept for a node goes with the node |

A signal updates only what reads it. Here the whole tree is declared again and compared. A press took 36 ms
with 10,000 nodes in the window and 550 ms with 100,000, without the drawing (`checks speed` on a shared cloud machine), so keep to a
few thousand. For long lists, `base.list` and `base.data_table` declare only the rows in view.
