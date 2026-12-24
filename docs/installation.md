# Installation

You need the Blood compiler and a C compiler, and on Linux the headers of GTK 4. The library itself comes with each
app as a Git submodule ([Your first app](first-app.md)), so there is nothing to install for it.

Apps open a window on Linux today. The other systems are in the works: see
[what works where](../README.md#what-works-where).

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

Install Blood with the same script as on Linux. You can then check and test everything that needs no window. Apps with
a window are untested: the AppKit host in `desktop/host/appkit*.m` has only run on Linux so far, with GNUstep in
place of AppKit. `scripts/first-mac.sh` compiles it, runs its checks, builds the gallery and says what to look at.
Please send us what it prints.

## Windows

Blood calls its Windows support experimental, and has published Windows builds since 0.0.21, one version after the
one pinned here. The library has no Windows host in this branch. For now, use WSL 2 and follow the steps for Linux.

## See that it works

This runs an example from the repository:

```sh
git clone -b nsh-port https://github.com/Rhein-Industries/blood-native.git
cd blood-native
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
