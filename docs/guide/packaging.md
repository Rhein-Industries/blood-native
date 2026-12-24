# Packaging

The package `bundler` turns a built program into something that people can install. It is a library. There is no
command that packages an app: you write a few lines of your own that call it.

Its tests read back what it writes. Nothing in the repository installs one of its packages or sends one to a store, so
try yours on real systems.

## A first sample

This program packs an app for Linux. Describe the app in a file `app.toml`:

```text
name = "Notes"
id = "com.example.notes"
version = "1.0.0"
icon = "icon.png"

[listing]
summary = "Short notes"
license = "MIT"
```

Then:

```blood
/// `pack APP_FOLDER PROGRAM OUT`, run after `blood build` made PROGRAM.
pub fn main() -> u8 {
    provide { std.sys.Host } {
        let args = std.os.args()
        if args.len() != 3 {
            std.sys.Stdio.eprintln("usage: pack APP_FOLDER PROGRAM OUT")
            return 2
        }
        match (try pack_linux(args[0].clone(), args[1].clone(), args[2].clone())) {
            .Ok(paths) => {
                for p in paths { std.sys.Stdio.eprintln(p) }
                0
            }
            .Err(problem) => {
                std.sys.Stdio.eprintln(problem.message)
                1
            }
        }
    }
}

pub fn pack_linux(folder: str, program: str, out: str) -> Vec<str> needs { std.sys.Fs, std.sys.Stdio } fails { bundler.Problem } {
    let read: Option<str> = try std.sys.Fs.read_text("$folder/app.toml")
    let .Some(text) = read else { fail bundler.Problem { message: "cannot read $folder/app.toml" } }
    let file = bundler.read_app(text)?
    for w in file.warnings { std.sys.Stdio.eprintln(w) }
    // The time of the release, in seconds since 1970. The same inputs and time make the same files.
    let packed = bundler.pack(file.app, .Linux, program, folder, out, 1767225600)?
    for w in packed.warnings { std.sys.Stdio.eprintln(w) }
    packed.paths.clone()
}
```

## What you get

| `os` | What `pack` writes into `out` | What is left to you |
|---|---|---|
| `.Linux` | a folder, the same as `.tar.gz`, a `.deb` and an `.rpm` | test them on the systems you support |
| `.Windows` | a folder, the same as `.zip`, an Inno Setup script, and an `.msix` if the app has an icon | run Inno Setup, sign |
| `.Macos` | the `.app`, not signed, and its entitlements if it has any | sign and notarize |

The program has to be built for that system. `pack` refuses a program of another kind, and for Linux takes x86_64 and
aarch64. An app needs an `id`, written as a reverse domain name. An id that starts with `com.example.` packs, with a
warning. A version looks like `1.2.0` or `1.2.0-beta.1`, and is `1.0.0` if you give none.

## `app.toml`

| Key | What it is |
|---|---|
| `name`, `names.de` | the name people see, and in other languages |
| `id` | names the app to every system. Never change it |
| `version`, `build` | the version, and a number that grows with each build |
| `icon` | a square PNG or SVG, or a table with `macos`, `windows`, `linux` |
| `assets` | files and folders that every package carries |
| `schemes`, `file_types` | links and files that open the app |
| `locales`, `single_instance`, `appearance` | languages, one run at a time, `light`, `dark` or `system` |
| `data_dir`, `log_dir` | where the app keeps its data: absolute or `${homeDir}/...` |
| `listing` | summary, description, license, maintainer and more, for software centers |
| `macos`, `linux`, `windows` | what only one system has, such as `linux.deb_depends` |

An unknown key is left out with a warning. You can also fill in a `bundler.App` in code.

`id` in `app.toml` and `id` of `system.App` should be the same.

## More

The package also has these, each on its own:

- `signing_steps` gives the `codesign` and `notarytool` commands for a macOS app. Your program runs them.
- `flatpak_manifest` writes the manifest of a Flatpak, and `flatpak_builder` the command that builds it.
- `app_dir` and `appimagetool` for an AppImage.
- `signtool` and `osslsigncode` for Windows programs.

## Licenses

A program holds code of the libraries it was built from. Ship their notices with it, see
[Project structure](../project-structure.md).

## Phones and the web

`bundler` is for desktops. For phones see [iOS](../../mobile/ios/README.md) and
[Android](../../mobile/android/README.md). For the web, `web/build.sh` makes a folder for any web server, see
[web/README.md](../../web/README.md).

## Traps

- A Linux app needs GTK 4 on the machine that runs it. The `.deb` and `.rpm` list it, the `.tar.gz` does not bring it.
- `pack` writes over what is at the same names in `out`. It refuses to write over your app's folder.
