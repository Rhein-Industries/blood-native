# Updater prompt

`base.updater_prompt` is what an app shows when there is a new version of it: the notes, whether to install it, how the
download goes, and when to install. It only shows and asks. Your app does the work and moves the stage on.

```blood
pub struct State { pub stage: base.UpdateStage = .Ask }
pub enum Msg { Update(base.UpdateAction) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let found = base.Update { app: "Notes", version: "2.4", current: "2.3", notes: "- Faster search" }
    base.updater_prompt(mut v, "update", found, s.stage) { action => Msg.Update(action) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Update(.Install) => s.stage = .Downloading { received: 0, total: .None }
        .Update(.Relaunch) => s.stage = .Installing
        .Update(_) => s.stage = .Ask
    }
}
```

It fills what it is put in: a window, or a [dialog](dialog.md).

## The update and its stage

A `base.Update` has `app`, `version`, `current` and `notes`. The notes are Markdown: headings, lists and paragraphs show
as such, and other marks show as they are.

`base.UpdateStage`:

| Stage | What shows |
|---|---|
| `.Ask` | The question, with Skip This Version, Remind Me Later and Install Update |
| `.Downloading { received, total }` | A bar and the megabytes. `total` may be `.None` |
| `.Ready` | Install on Quit, and Install and Relaunch |
| `.Installing` | A spinner |
| `.Failed(why)` | The reason, and Close |

`base.download_label(received, total)` writes the megabytes.

## Options

`base.UpdaterPromptOptions`:

| Option | Default | What it does |
|---|---|---|
| `can_install` | `true` | Off: the checkbox of `automatic` does not show. The button is still Install Update and sends `Install`; open the download page then |
| `automatic` | none | With a value, a checkbox that asks to install updates without asking |
| `style` | none | |

## Messages

`base.UpdateAction`: `Skip`, `Later`, `Install`, `Cancel`, `Automatic(bool)`, `InstallOnQuit`, `Relaunch`, `Close`.

## Keys

The buttons are reached with Tab and pressed with Enter or Space.

## Screen readers

It is a region called "Software Update", and a failure is an alert.

## Limits

All its words are in English, and there is no option to change them.

## Differences from nsh

nsh's prompt is a window that its updater opens by itself. This one shows the stage you give it, where you put it. The package `updater` has the parts that
check, download and install: it is not wired to the prompt.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
The prompt has not been tried with a real update.
