# Documentation

blood-native lets you write an app once in [Blood](https://github.com/anomalyco/blood) and shows it with the platform's own
views, text and input. It is a port of [Native Shell](https://github.com/longbridge/nsh) (nsh), which does the same for Rust
and TypeScript.

## What native means here

Your app describes its view. A **host** for each platform makes real views from that: GTK 4 widgets on
Linux, AppKit's on macOS and so on. So these things come from the system and behave as people know them:

- text fields with the cursor, the selection and the input methods of the platform
- scrolling
- screen readers
- keyboard focus
- the light or dark appearance and reduced motion

The look belongs to you. The components in `base` have a calm look that follows a theme; you can change every part
of it, or draw your own.

What you give up, compared to nsh: there is no TypeScript, no signal graph, and a changed app starts again instead of going on. An app is one compiled
program. The gain is a model that fits on one page.

## The model

```blood
@derive(Copy) pub struct State { pub on: bool = false }
@derive(Copy) pub enum Msg { Turn(bool) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.switch("light", s.on, label: "Light") { on => Msg.Turn(on) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg { .Turn(on) => s.on = on }
}
```

The state decides what is shown. The user does something, which becomes a message. The message changes the state.
The library draws again and changes only the native views that differ.

## Start here

1. [Installation](installation.md): what each system needs
2. [Your first app](first-app.md): a counter, step by step, with a test
3. [Project structure](project-structure.md): files, packages and updates
4. [State and messages](state.md): the model in full, drawing twice, keys and identity
5. [Components](components.md): use them and write your own
6. [Background work](background-work.md): timers, files, programs, loading, progress
7. [The window](window.md): its keys and size, a title bar of your own, what is dropped on it
8. [The desktop around the window](system.md): dialogs, notifications, the panel, links, media keys, displays
9. [Networking](networking.md): requests, streams, WebSockets, tests without a network
10. [Pictures and fonts](pictures-and-fonts.md): from files and from memory, how loading stands, a PNG of what shows
11. [Views of the platform's own](native-elements.md): a map, a camera or a widget that you have as part of an app
12. [Languages](languages.md): translations, formats, a language chosen in the app, time zones
13. [Apps in a terminal](terminal.md): keys, mouse, clipboard, how an app ends, what users can set

Then:

- [The components of `base`](elements/README.md): one page for each, with a sample, options, messages and keys
- An app that runs: [storage](guide/storage.md), [files](guide/files.md), [log and crashes](guide/log.md)
- [Architecture](architecture.md): how an update travels from your state to the screen
- [What works where](../README.md#what-works-where): the state of each platform
- `examples/`: a counter, a task list, an app that works in the background, and a gallery of all components
- `blood show NAME`, for example `blood show base.select`: the comment and the code of anything public
- [Notes for contributors](dev/README.md)

## Guides

One for each subject, with samples that compile:

- **Looks:** [styling](guide/styling.md), [layout](guide/layout.md), [text and fonts](guide/text-and-fonts.md), [themes and Tailwind](guide/themes-and-tailwind.md), [pictures](guide/pictures.md), [canvas](guide/canvas.md), [animation](guide/animation.md)
- **Use:** [forms and keyboard](guide/forms-and-keyboard.md), [gestures](guide/gestures.md), [scrolling](guide/scrolling.md), [lists and tables](guide/lists.md), [navigation](guide/navigation.md), [accessibility](guide/accessibility.md), [languages](guide/languages.md)
- **The world outside:** [device and environment](guide/device-and-environment.md), [files](guide/files.md), [storage](guide/storage.md), [programs](guide/programs.md), [network](guide/network.md), [errors and cancelling](guide/errors.md)
- **Making it:** [the tool `blood-native`](guide/command-line.md), [testing and debugging](guide/testing.md), [packaging](guide/packaging.md), [updates](guide/updates.md)

What no page says is in the comments of the code; most public names have one.
