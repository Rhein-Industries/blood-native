# Languages

[Languages](../languages.md) shows how an app gets translated texts, how it writes dates and numbers, and what each
platform does with a language that was chosen in the app. This page adds what an app does besides.

## Words of the components

A component that says something by itself has an option for it, such as `clear_label` of `base.input` or `back_label`
of `base.nav_page`. They are in English until you set them. `base` brings no translations of them, so a translated app
passes its own words, and `v.say` is how:

<!-- blood: with
@derive(Eq, Show) pub enum Text { Back }

impl i18n.Phrase for Text {
    fn key(p: Self) -> str { "back" }
    fn values(p: Self) -> Vec<(str, str)> { [] }
    fn amount(p: Self) -> i18n.Amount { .None }
    fn languages() -> Vec<str> { ["en", "de"] }
    fn written(language: str, _key: str) -> Option<str> { if language == "de" { .Some("Zurück") } else { .Some("Back") } }
}
-->
<!-- blood: needs Dep { name: "i18n" } -->
```blood
pub fn page(mut v: native.View<bool>) {
    let back = v.say(Text.Back)
    base.nav_page(mut v, title: "Inbox", back_label: back) { mut v => v.text("body", "…") }
}
```

A function of your own that calls a component with your words says each of them once.

## Right to left

`env.rtl` is true when the app's language or the system says so. Then rows start on the right, and `base` mirrors arrows
and arrow keys. `v.is_rtl()` says it for the container being filled. `style.new().ltr()` keeps a box left to right, such
as a box of code, and `.rtl()` the other way. In your own drawings, mirror what points to the next or the previous thing.

## Traps

- Do not build a sentence out of pieces. Use one text with `%{name}`, so that a translator can change the order.
- Do not format numbers with `"${x}"` where a user reads them. Use `v.formats()`.
- Keep buttons and labels free to grow: German is often much longer than English.
