# Languages

An app speaks its user's language in two ways: with texts that you have translated, and with dates, numbers and prices
written as people do where the user lives. Both follow the user's settings, and both can change while the app runs.
`examples/languages` is an app in five languages that does all of what is on this page.

## The files with texts

Put a folder `locales` beside the `package.blood` of your app, with a file for each language, named by it: `en.toml`,
`de.toml`, `zh-Hans.toml`. YAML (`.yml`, `.yaml`) and JSON (`.json`) do as well, and so do several files of one language,
such as `settings.de.yml`, also in folders of their own.

```toml
# app/locales/en.toml
hello = "Hello, %{name}!"

[files]
zero = "No files yet"
one = "%{count} file"
other = "%{count} files"
```

- `%{name}` is a place for a value.
- `files.zero`, `files.one` and `files.other` are the forms of one text. The number decides, by the rules of the language: Polish
  has `one`, `few`, `many` and `other`. `zero` is optional everywhere.
- With `%{place}` instead of `%{count}` the forms are those of an order: `one = "%{place}st"`.
- One file can have all languages: it says `_version: 2` at the top, and has a text for each language under a key.

Every `blood-native build`, `run`, `dev`, `test`, `check` and `package` writes the texts as code, in `app/texts.blood`: an enum
with a variant for each text and a field for each value. The texts of all languages are in it, so the app needs no files at
run time. Commit it. A file that cannot be read stops a build, as the app would lack a language.

Without that command, the package behind it does the same. It starts in the folder of the library, because it has to work also
while your app does not compile:

```sh
(cd blood-native && blood run packages/texts -- ../app)
```

<!-- blood: with
/// What `packages/texts` would have written.
@derive(Eq, Show) pub enum Text { Hello { name: str }, Files { count: i64 }, Price, Meeting { time: str }, Title, English, German }

impl i18n.Phrase for Text {
    fn key(p: Self) -> str { match p { .Hello { .. } => "hello", .Files { .. } => "files", .Price => "price", .Meeting { .. } => "meeting", .Title => "title", .English => "english", .German => "german" } }
    fn values(p: Self) -> Vec<(str, str)> { match p { .Hello { name } => [("name", name.clone())], .Meeting { time } => [("time", time.clone())], _ => [] } }
    fn amount(p: Self) -> i18n.Amount { match p { .Files { count } => .Count(count), _ => .None } }
    fn languages() -> Vec<str> { ["en", "de"] }
    fn written(language: str, key: str) -> Option<str> {
        match (language, key) {
            ("en", "hello") => .Some("Hello, %{name}!"), ("de", "hello") => .Some("Hallo, %{name}!")
            ("en", "files.one") => .Some("%{count} file"), ("en", "files.other") => .Some("%{count} files")
            ("de", "files.one") => .Some("%{count} Datei"), ("de", "files.other") => .Some("%{count} Dateien")
            ("en", "price") => .Some("Price"), ("de", "price") => .Some("Preis"), ("en", "meeting") => .Some("At %{time}"), ("en", "title") => .Some("Files"), ("de", "title") => .Some("Dateien")
            ("en", "english") => .Some("English"), ("en", "german") => .Some("Deutsch")
            _ => .None
        }
    }
}
pub fn app_zone(name: str) -> Option<dates.Zone> { dates.Zone.packed_in([("Asia/Tokyo", "32400=JST ||JST-9")], name) }
-->

## Say something

```blood
pub struct State { pub name: str = "Ada", pub count: i64 = 1, pub price: f64 = 9.5 }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.use_languages(Text.languages())
    v.text("hello", v.say(Text.Hello { name: s.name.clone() }))
    file_count(mut v, s.count)
    v.text("price", "${v.say(Text.Price)}: ${v.formats().currency(s.price, "EUR")}")
    language_buttons(mut v)
}

/// A component gets no texts handed in: it says them to the view it is given.
fn file_count(mut v: native.View<Msg>, count: i64) {
    v.text("files", v.say(Text.Files { count }))
}
```

`v.use_languages` stands at the top of `draw`. It says which languages the app has, the first for users who read none of them.
From then on:

- `v.say` puts a text into words. A misspelled text or a forgotten value does not compile.
- `v.formats()` writes numbers, percentages, currencies, units, lists, dates and times.
- The components of `base` that show dates and numbers follow, and so do the standard items of menus, such as "Copy".
- An app in Arabic, Hebrew or Persian runs from right to left: rows, padding, menus, the arrow keys.
- Chinese and Japanese texts get the forms of characters that belong to them, where the platform has fonts for both.

A text in another language than the app says so with `style.new().lang("ja")`, for the same reason.

In `on`, `cx.say` and `cx.formats` do the same, for a notification or the title of the window. A value of `Text` says what is
meant, not how it reads. Keep it in your state rather than the words, and a message that is on screen changes its language
like everything else.

## Which language it is

The user's system has a list of languages, the best first. The app shows the first one that it has: someone who reads
Danish, German and English sees the German texts of an app that has no Danish ones. A `de` text serves `de-AT` too.

Users can choose another one inside the app:

```blood
pub enum Msg { Language(Option<str>) }

fn language_buttons(mut v: native.View<Msg>) {
    v.button("system", "System", .Language(.None))
    v.button("en", v.say(Text.English), .Language(.Some("en")))
    v.button("de", v.say(Text.German), .Language(.Some("de")))
}

pub fn on(mut _s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Language(tag) => {
            cx.language(tag)
            cx.title(cx.say(Text.Title))
        }
    }
}
```

The next picture is in that language, with its formats and direction. `cx.language(.None)` goes back to the user's. The choice holds
while the app runs: save it with the rest of your settings and set it again at the start.

| Call | What it is |
|---|---|
| `v.language()` | The language of the texts, such as `de`: one that the app has |
| `v.locale()` | Whose dates and numbers are written, such as `de-CH`, with the user's own hours, first weekday and separators |
| `v.regional()` | The settings one by one: languages, time zone, units and more |

The two can differ. Someone in Zurich can have an English system with Swiss dates, and gets both.

What the platforms do so far:

| | Linux (GTK) | Browser | Windows | Terminal | macOS, iOS, Android |
|---|---|---|---|---|---|
| Direction, texts, formats and menus in the language chosen in the app | yes | yes | yes | yes | yes |
| The list of the user's languages | yes | yes | yes | yes | yes |
| Dates and numbers of another country than the language | yes | no | yes | yes | no |
| Separators that the user chose | yes | no | yes | no | no |
| Text fields and the forms of characters in the language of the app | yes | yes | yes | as the terminal has them | no, in the system's |
| Voice of a screen reader in the language of the app | no | yes | no | no | no |

## Before you ship

`blood-native check` warns if a language lacks a text or a form of one, and if a translation has another placeholder than the
original:

```text
warn locales: `de` key "hello" has placeholders `%{nam}` (expected `%{name}` from `en`)
warn locales: `de` is missing 1 key: "files.other"
```

For a build server, `blood run packages/texts -- --check ../app` writes nothing and ends with an error in these cases, and also
if `texts.blood` is not up to date. The function behind it is `texts.update`, for a tool or a test of your own.

## See changes at once

Under `blood-native dev`, the running app shows each change of a translation as soon as the file is saved, and stays where it is:
a half-written form is still there. For a new text or a new value the app is built and started again, as for any other change
of the code. So far it is only the app on Linux that takes the new words while it runs. On macOS and Windows it is built and
started again for them too.

Without `blood-native`, let the package watch the files, and tell the app where the newest texts are:

```sh
(cd blood-native && blood run packages/texts -- --watch --live /tmp/texts.json ../app) &
BLOOD_NATIVE_TEXTS=/tmp/texts.json blood run app
```

## Texts from elsewhere

`cx.add_texts` takes texts that come while the app runs, from a server for example. They replace those with the same key, and can
bring a language that the app did not have. `v.messages().text("offer.title")` says one that has a key only at run time.

```blood
fn take_texts(json: str, mut cx: native.Cx<Msg>) {
    if (try i18n.Translations.from_json(json)).ok() is .Some(more) { cx.add_texts(more) }
}
```

A package with components can bring its own texts. `blood run packages/texts` with its folder writes them, as `blood-native` does
it for apps only. They go by the language of the app that uses it.

## Dates in other time zones

Times come out in UTC or in a zone that you name. Linux and macOS have files with the rules of all zones, which
`dates.Zone.load` reads. An app that needs one everywhere lists it in its `app.toml`:

```toml
time_zones = ["Asia/Tokyo", "Europe/Berlin"]
```

Then `app/zones.blood` is written as well, with about a kilobyte for each zone, daylight saving time included. On Windows, which
has no such files, it stays as it was written on another system:

```blood
fn meeting(mut v: native.View<Msg>, at: std.time.Timestamp) {
    let .Some(tokyo) = app_zone("Asia/Tokyo") else { return }
    v.text("there", v.say(Text.Meeting { time: v.formats().date_time(tokyo.moment(at), .Medium, .Long) }))
}
```

The rules are those of the computer that ran the command. Run it again when a country changes its clocks.

## Test it

```blood
impl rig.App<Msg> for State {
    fn draw(s: State, mut v: native.View<Msg>) { docs_languages.draw(s, mut v) }
    fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) { docs_languages.on(mut s, move msg, mut cx) }
}

test "the app speaks its user's language" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<State, Msg>(State {})
        r.tell([.Languages(["de-AT", "en"])])
        assert r.has_text("Hallo, Ada!") && r.has_text("1 Datei")
        r.press(["en"])
        assert r.has_text("Hello, Ada!") && r.has_text("Price: €9.50")
    }
}
```

## Languages that have formats

German, English, Spanish, Persian, French, Hindi, Indonesian, Italian, Japanese, Korean, Dutch, Polish, Portuguese, Russian,
Swedish, Thai, Turkish, Vietnamese and Chinese, with the customs of their countries. Texts can be in any language, but one
that is not in this list has its dates and numbers in American English. An app that
formats anything has all of this: code and data make it about 400 kilobytes larger. There is no way yet to leave languages out.
