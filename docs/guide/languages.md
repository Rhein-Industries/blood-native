# Languages

Your words are yours to translate. The package `i18n` reads translation files, picks the user's language and writes
numbers and dates as that language does. `base` and `native` do not use it: the few words that components say by
themselves are options, in English until you set them.

## A first sample

<!-- blood: needs Dep { name: "i18n" } -->
```blood
pub struct State { pub words: i18n.Messages, pub files: i64 = 3 }

pub enum Msg { Languages(Vec<str>), German }

pub fn start() -> State {
    let words = i18n.Messages {}
    words.translations.set("en", "title", "Files")
    words.translations.set("en", "files.one", "%{count} file")
    words.translations.set("en", "files.other", "%{count} files")
    words.translations.set("de", "title", "Dateien")
    words.translations.set("de", "files.one", "%{count} Datei")
    words.translations.set("de", "files.other", "%{count} Dateien")
    State { words: move words }
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    let spoken = v.regional().languages
    v.view("page", style.new().fill().pad(16.0).gap(8.0)) { mut v =>
        v.on_appear(.Languages(spoken.clone()))
        v.on_change("languages", spoken, .Languages(spoken.clone()))
        v.text("title", s.words.text("title"))
        v.text("count", s.words.count("files", s.files, []))
        v.button("german", "Deutsch", .German)
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Languages(all) => s.words.languages = i18n.parse_languages(all)
        .German => s.words.set_locale(i18n.Locale.parse("de"))
    }
}
```

`Messages` lives in your state. The next draw after a change reads the new language.

- `text(key)`, `fill(key, args)`: a text, with `%{name}` replaced.
- `count(key, n, args)`: by the plural rules of the language: `key.one`, `key.few`, `key.other` and so on, and
  `key.zero` for 0.
- `place(key, n, args)`: `1st`, `2nd` and so on. `choose(key, value, args)`: one of several cases.
- A key that no language has shows as `<tag>.<key>`, so a gap is easy to see.
- A language that lacks a key falls back: `zh-Hant-TW`, `zh-Hant`, `zh`, then `en`.

`i18n.check(translations)` lists problems, such as arguments that differ between languages, and
`i18n.missing_keys` what a language lacks.

## Files

`add_file(path, text)` reads YAML, JSON or TOML, by the extension, in two layouts: one file for each language, named by
it (`en.yml`, `app.zh-CN.json`), or one file for all with `_version: 2` at the top and each text by language. The call
takes the text, not a path to read; your app reads the file. `to_json` and `from_json` put all of it into one text, for
a build step that puts it into the program.

## Numbers, dates, lists

<!-- blood: needs Dep { name: "i18n" } -->
```blood
pub fn total(locale: str, amount: f64) -> str {
    let f = i18n.Formats.of(locale)
    "${f.currency(amount, "EUR")}, ${f.percent(0.5)}"
}
```

`Formats.of(tag)` also has `number`, `integer`, `compact`, `unit`, `date`, `time`, `date_time`, `relative` ("in 3 days")
and `list`. `v.locale()` is the user's language with what they set for their country, such as `de-AT-u-hc-h12`; give
it to `Formats.of`. A language without built-in data gets `en-US`. `i18n.Collator.of(tag)` sorts texts as the
language does.

The date and time components of `base` read `v.locale()` by themselves.

## Right to left

`env.rtl` is true when the system says so. Then rows start on the right, and `base` mirrors arrows and arrow keys.
`v.is_rtl()` says it for the container being filled. `style.new().ltr()` keeps a box left to right, such as a box of
code, and `.rtl()` the other way. In your own drawings, mirror what points to the next or the previous thing.

## Words of the components

A component that says something by itself has an option for it, such as `clear_label` of `base.input`, `back_label` of
`base.nav_page` or `empty` of `base.list`. A translated app passes its own words each time. Set them in a function of
your own so that you say it once.

There is no ready set of translations of these words, and no check that lists the ones you forgot.

## What differs per platform

The user's languages come from the host: the GTK host tells only the first one, the others tell all of them. A terminal
reads them from `LANG`, `LC_ALL`, `LC_MESSAGES` and `LANGUAGE`. Right to left comes from the system's setting, on Linux
from GTK. Time zone, clock and first weekday are not told by the GTK host: see
[Device and environment](device-and-environment.md#what-each-host-reports).

## Traps

- Do not build a sentence out of pieces. Use one text with `%{name}`, so that a translator can change the order.
- Do not format numbers with `"${x}"` where a user reads them.
- Keep buttons and labels free to grow: German is often much longer than English.
