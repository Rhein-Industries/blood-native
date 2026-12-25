# Installation

You need the Blood compiler and a C compiler, and on Linux the headers of GTK 4. The tool `blood-native` makes and runs apps. It
fetches the library itself for each app.

Apps are known to work on Linux, in a window and in a terminal, and in browsers. The hosts for macOS, Windows, iOS and
Android are new and have not run on the real system: see [what works where](../README.md#what-works-where).

## Linux

GTK 4.14 or newer and Clang 16 or newer.

```sh
# Ubuntu 24.04 and newer, Debian 13 and newer
sudo apt install libgtk-4-dev clang git

# Arch
sudo pacman -S gtk4 clang git
```

Then Blood:

```sh
curl -fsSLO https://github.com/anomalyco/blood/raw/HEAD/tools/install/install.sh
sh install.sh
export PATH="$HOME/.blood/bin:$PATH"
blood --version
```

Put the `export` line into your shell's profile to keep it. The library pins its compiler, `0.0.20` at the moment, in
`workspace.blood`. Blood downloads that version by itself when you use it for the first time.

| Distribution | State |
|---|---|
| Ubuntu 24.04, x86-64 | All tests and window checks run on it. |
| Debian, Arch, arm64 | The header folders are listed, but nobody has tried it. |
| Fedora | Does not build. GTK's headers point to `/usr/lib64` there, and Blood 0.0.20 refuses that folder. |

Blood's builds need glibc 2.27 and an Intel Haswell, AMD Zen or newer processor.

## macOS

macOS 15 or newer on Apple Silicon, with the Command Line Tools:

```sh
xcode-select --install
```

Install Blood with the same script as on Linux. Then run `scripts/first-mac.sh` in a checkout of the library. It builds the
host for AppKit, runs all checks and lists what to look at by hand. Nobody has done this on a real Mac yet: so far
the host has only run on Linux, against a stand-in for AppKit. Please
[tell us](https://github.com/Rhein-Industries/blood-native/issues/new/choose) what you find.

## Windows

The library has a host for Windows that has only run under Wine so far. Trying it on Windows takes some patience: Blood
calls its Windows support experimental, and its first build for Windows is 0.0.21, one version after the one pinned
here. Blood 0.0.22 refuses some of the library's code, so changing the pin is not enough. To work on an app now, use WSL 2 and
follow the steps for Linux.

## The tool

Build `blood-native` from a checkout of the library, and put it into a folder of your `PATH`:

```sh
git clone -b nsh-port https://github.com/Rhein-Industries/blood-native.git
cd blood-native
mkdir -p ~/.local/bin
blood build blood_native.main -o ~/.local/bin/blood-native
blood-native doctor
```

`doctor` says what your machine lacks for building apps, and how to get it. Then make [your first app](first-app.md).

## Terminals

The package `console` shows an app in a terminal. It needs what the list for your system above says, but no GTK:

```sh
blood run terminal_tasks.main
```

[Running in a terminal](project-structure.md#running-in-a-terminal) shows what an app has to do for it.

## Browsers

The package `web` runs an app in a page, as WebAssembly with the browser's own elements. Its [notes](../web/README.md) say how to build
and serve one.

## Phones

`mobile` runs an app on iPhone and iPad, and needs a Mac with Xcode: see [its notes](../mobile/ios/README.md). `android` needs the
Android SDK and NDK, and a device or emulator with Android 9 on arm64: see [its notes](../mobile/android/README.md). Nobody
has run either of them on a phone yet.

## See that it works

This runs an example, in the checkout of the library:

```sh
blood run counter.main
```

`blood run tasks.main` shows a small task list and `blood run gallery.main` every component. The gallery takes a minute or
more to build the first time.

## When something is wrong

| You see | Do this |
|---|---|
| Blood does not find `clang`, or finds an old one | Name it: `BLOOD_CC=clang-19 blood run counter.main` |
| `gtk/gtk.h` not found | Install the headers of GTK 4. If your system keeps them elsewhere, add the folder to `c_flags` in `desktop/package.blood`. |
| The program ends at once with status 2 | It found no display. Over SSH or in a container, run it with `xvfb-run -a`. |
| Drawing errors in a virtual machine | Set `GSK_RENDERER=cairo`, so that GTK draws without the graphics card. |
| `Killed` during `blood test` | The tests of the whole repository take more than 9 GB at once. Run `scripts/test.py`, which takes them in parts, or name a folder: `blood test native`. |
