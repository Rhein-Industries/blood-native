# Contributing

Thank you for looking into it. This is a beta that changes quickly, so a short word before a large change saves work: open
an issue and say what you have in mind.

- **A bug:** use the [form](https://github.com/Rhein-Industries/blood-native/issues/new/choose). A small app that shows it is worth
  more than a long description.
- **A small repair, a test, a clearer sentence:** send a pull request right away.
- **Something from Native Shell that is missing here:** see [Porting from nsh](docs/dev/porting.md).

Security problems do not belong in a public issue. Report them privately on GitHub:
[Security, Report a vulnerability](https://github.com/Rhein-Industries/blood-native/security/advisories/new).

## Set up

[Installation](docs/installation.md) lists what each system needs. For all checks on Linux you also need these:

```sh
sudo apt install xvfb xauth python3 openbox xdotool x11-utils dbus python3-gi gir1.2-gdkpixbuf-2.0 xclip
```

`scripts/check.sh` says what it leaves out if one of them is missing.

Then:

```sh
git clone -b nsh-port https://github.com/Rhein-Industries/blood-native.git
cd blood-native
blood check
```

Work on a branch from `nsh-port`. `main` still holds the first version.

[Notes for contributors](docs/dev/README.md) explain how the library is built, with a [map](docs/dev/repository-map.md) and a page on
[what is odd in Blood](docs/dev/blood.md).

## Check a change

While you work, check only what you touch:

```sh
blood check base
blood test base -k "slider"
blood lint base
```

Before you send it, run everything once. The script leaves out what your machine lacks the tools for, and says so at the end:

```sh
scripts/check.sh
scripts/check.sh types tests    # only these parts; the head of the script lists them all
```

| Step | On its own |
|---|---|
| Docs: samples, links, names in the text, table of packages, and the gallery's list of pages | `scripts/docs.py --check`, `scripts/gallery.py --check` |
| Types and ownership | `blood check` |
| Lint, which has to find nothing in our own code | `scripts/check.sh lint` |
| All tests, in parts, for 8 GB of memory | `scripts/test.py` |
| A new app of `blood-native`, from the first command to its package | `scripts/check.sh app` |
| Real widgets of this platform, on Linux without a display through Xvfb | `scripts/check.sh widgets` |
| What a screen reader is told of the task list and of every page of the gallery, on Linux | `scripts/check.sh access` |
| The network, against servers on your machine | `scripts/check.sh network` |
| The hosts, a phone's loop, WebAssembly and browsers, each with its own tools | `scripts/check.sh host mobile android wasm web gnustep win32` |

The checks of the GTK host need Clang's sanitizers: `libclang-rt-18-dev` on Ubuntu 24.04. Those with a screen reader need
`python3-gi`, `gir1.2-atspi-2.0`, `at-spi2-core`, `dbus` and `xdotool`.

If you changed `native/` or `packages/layout`, measure before and after, and put both numbers into the pull request:

```sh
blood build checks.main --release -o checks-app
./checks-app speed   # the time of one update with 10,000 and 100,000 nodes
./checks-app soak    # the memory after 20,000 updates, on Linux
```

A `skipped` or `refused` test counts as a failure. Do not run two `blood` commands at once in one checkout.

## What a change needs

- **One purpose.** A repair and a cleanup are two pull requests.
- **A test** that fails without it. For behavior on screen that is a test with `rig` that acts like a user.
- **A look.** If it changes what people see, look at it in a real window, light and dark, and put a picture into the
  pull request. A passing test does not see.
- **Comments.** Every public name has a `///` line that says what the name does not. Say why, not what, elsewhere.
- **Docs.** If a page describes what you changed, change the page. After that run `scripts/docs.py` and commit `docs/samples/`.
- **Honest words.** Say what you ran and where, and what you only compiled. Leave no stub that pretends to work.
- **Files that scripts write** stay in step: `scripts/gallery.py` after a new page of the gallery, `blood pkg lock` after a change
  of dependencies, and `blood run writer.main` after one of what `blood-native new` or its programs for the platforms contain.
  It writes them to `packages/cli/made`, where `blood check` finds out when new apps would not compile any more.

Follow the style of the code around it. `blood guide naming` and `blood guide style` say what is usual in Blood.

## Pull requests

Describe the problem first, then the change, then how you checked it. Commit messages are one plain sentence that says what the
change does, for example `Keep the focus in a dialog when its last button goes away`.

If a tool wrote part of the change, read and test every line of it first. You answer for it.

The workflows in `.github/workflows` run the checks on Linux and macOS, and those of the Win32 host under Wine.

## License

What you contribute is under the [MIT license](LICENSE) of this repository. Code taken over from Native Shell stays under the
[Apache License 2.0](LICENSE-APACHE), and its file says so in the first line. Do not bring in code from elsewhere without naming its
license in `NOTICE`.
