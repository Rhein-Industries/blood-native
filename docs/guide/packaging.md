# Packaging

`blood-native package` builds an app and makes what people install. It uses the package `bundler`, which you can also
call from code of your own. [Command line](command-line.md#get-the-tool) says how to get the tool.

The tests of `bundler` read back what it writes. Nothing in the repository installs one of its packages or sends one to
a store, so try yours on real systems.

## A first sample

In the folder of the app:

```sh
blood-native package
```

The packages are in `build/package`.

## What you get

| System | Made by default | Also, with `--format` | What is left to you |
|---|---|---|---|
| Linux | a folder, `.tar.gz`, `.deb`, `.rpm` | `appimage` (needs `appimagetool`), `flatpak` (needs `flatpak-builder` and `flatpak`) | test them on the systems you support |
| Windows | a folder, `.zip`, an Inno Setup script, and `.msix` if the app has an icon | `setup` (needs `ISCC.exe`, on Windows only) | run Inno Setup, sign |
| macOS | the `.app` | `zip`, `pkg` | sign and notarize |

`--target` names another system: `linux-x64`, `linux-arm64`, `macos-arm64`, `macos-x64`, `windows-x64` or `windows-arm64`.
Building for another system needs a Blood compiler that can do it. `--program FILE` packages a program that was built
elsewhere. `-o` writes somewhere else, `--run` starts the packaged app, and `--app-version`, `--build`, `--name`,
`--id` and `--icon` go before what `app.toml` says.

On a Mac `package` signs the app, by default for that machine alone (`--sign -`). `--sign` or `BLOOD_NATIVE_SIGN` names
a certificate, `--notarize` a `notarytool` profile, `--installer-sign` the certificate for a `.pkg`. Elsewhere nothing
is signed, and the tool prints the commands to run on a Mac. **No app of this library was signed or notarized on a
real Mac.**

With `SOURCE_DATE_EPOCH` set, two runs on the same inputs make the same files.

The program has to be built for the system. An app needs an `id`, written as a reverse domain name. An id that starts
with `com.example.` packs, with a warning. A version looks like `1.2.0` or `1.2.0-beta.1`.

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

`[window]` (`title`, `width`, `height`, smallest and largest size), `theme`, `tailwind`, `quit_mode`, `updater`,
`[status_bar]`, `[launch_screen]`, `[web]` and `[android]` are keys too: the list is in `packages/bundler/read.blood`.
The program that `blood-native` writes uses the id, the name, `[window]`'s title, width and height, `appearance`, `theme`,
`tailwind`, `assets`, `quit_mode`, `single_instance`, `schemes`, `file_types`, the links, `data_dir` and `log_dir`. Your code reads the rest with
`app.About.settings()`, and the hosts do not act on all of it. The id also names the window, so that the desktop shows the app's icon with it.

`blood-native check` says what in the file cannot be used. An unknown key is left out with a warning. You can also fill in a `bundler.App` in code.

A program of your own that calls `system.run` gives the same `id` to `system.App`.

## Code that ships with the app

`assets` in `app.toml` names files and folders that the packages carry. In code, `app.About.asset("asset:/sounds/bell.wav")`
gives the place of one. An app that was not made by `blood-native` has no `app.About` unless it provides it.

## From your own code

Without the tool, a few lines call `bundler`. Describe the app in a file `app.toml`:

```text
name = "Notes"
id = "com.example.notes"
version = "1.0.0"
icon = "icon.png"

[listing]
summary = "Short notes"
license = "MIT"
```

Then this program packs it for Linux:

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
    for w in file.warnings { std.sys.Stdio.eprintln("app.toml:${w.line}: ${w.text}") }
    // The time of the release, in seconds since 1970. The same inputs and time make the same files.
    let packed = bundler.pack(file.app, .Linux, program, folder, out, 1767225600)?
    for w in packed.warnings { std.sys.Stdio.eprintln(w) }
    packed.paths.clone()
}
```

## The rest of `bundler`

It also has these, each on its own:

- `signing_steps` gives the `codesign` and `notarytool` commands for a macOS app. Your program runs them.
- `flatpak_manifest` writes the manifest of a Flatpak, and `flatpak_builder` the command that builds it.
- `app_dir` and `appimagetool` for an AppImage.
- `signtool` and `osslsigncode` for Windows programs.

## Licenses

A program holds code of the libraries it was built from. Ship their notices with it, see
[Project structure](../project-structure.md).

## Phones and the web

`package` makes packages for desktops only. `blood-native build --target web` writes the folder of a web site into
`build/web`; see [web/README.md](../../web/README.md). `--target android` and `--target ios` write the library that an
app is made around, not an app: see [Android](../../mobile/android/README.md) and [iOS](../../mobile/ios/README.md).

## Traps

- A Linux app needs GTK 4 on the machine that runs it. The `.deb` and `.rpm` list it, the `.tar.gz` does not bring it.
- `package` writes over what is at the same names in the output folder. It refuses to write over your app's folder.
