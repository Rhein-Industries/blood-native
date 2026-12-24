# Emoji picker

`base.emoji_picker` shows a search, tabs for the groups, the emoji and a choice of skin tone. `base.emoji_button` is a
button that opens it.

```blood
pub struct State { pub recent: Vec<str> = [], pub tone: pickers.SkinTone = .None, pub message: str = "" }
pub enum Msg { Picked(base.EmojiPick) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.emoji_button(mut v, "emoji", recent: s.recent.clone(), skin_tone: s.tone, label: "Add an emoji") { x => Msg.Picked(x.clone()) }
    v.text("message", s.message)
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Picked(x) => {
            s.message.push(x.emoji)
            pickers.add_recent(mut s.recent, x.base, 27)
            s.tone = x.skin_tone
        }
    }
}
```

The picker keeps neither the recent emoji nor the skin tone. The app does, as above.

The emoji and their English names are from Emojibase. An app that ships the picker ships
`packages/pickers/data/emoji.LICENSE.txt` with it.

## Messages

A `base.EmojiPick`: `emoji` with the skin tone, `base` without it, `name` and `skin_tone`.

## Options

`base.EmojiPickerOptions`:

| Option | Default | What it does |
|---|---|---|
| `recent` | `[]` | Recent emoji, newest first, without skin tones |
| `skin_tone` | `.None` | The tone to start with |
| `groups` | all | The `pickers.EmojiGroup`s to show, in this order |
| `columns` | `0` | Cells in a row. `0`: 9, or 8 on touch screens, where the sheet of an emoji button takes as many as fit. Fewer if there is no room |
| `newest` | 15.1 | Emoji and tones added after this Emoji version are left out. `.None` shows all |
| `names` | `[]` | Names and keywords in your language |
| `searchable` | `true` | The search field |
| `query` | `""` | The text the search starts with |
| `tabs` | `true` | Tabs of the groups. Not below a height of 190 |
| `tones` | `true` | The skin tone button |
| `preview` | `true` | A line that names the highlighted emoji. Not on touch screens or below a height of 240 |
| `autofocus` | `false` | Takes the focus when it first shows, except on touch screens |
| `label` | `"Emoji"` | What a screen reader calls it |
| `words` | English | `base.EmojiWords` |
| `style` | none | The picker is 392 points high unless this says otherwise |

`base.EmojiButtonOptions` has these except `autofocus`, and `stays_open` (stays open after a pick), `icon`, `variant`
(`.Ghost`), `size` and `enabled`. Its `style` is the look of the button.

`newest` is 15.1 because older systems have no pictures for later emoji. Which emoji you see depends on the fonts of the
system.

## Keys

| Key | What it does |
|---|---|
| Up, Down, Page Up, Page Down | Move through the grid |
| Left, Right | Move along the cells while the search is empty; then they move the caret |
| Enter | Takes the highlighted emoji; Space too without a search |
| Home, End | First and last, without a search |
| Escape | Folds up the skin tones, then clears the search, then closes a popup |

## Screen readers

The picker is a group with its `label`. The tabs are tabs named by group. The emoji are options of a list, named by their
names. The skin tone choices are radios.

## Differences from nsh

`base` draws the whole picker. You cannot add a header or a footer or draw a cell.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
