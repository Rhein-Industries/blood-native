# Updates

The package `updater` checks a feed for a newer version, downloads it, checks its hash and signature, and puts it in the
place of the app. `base.updater_prompt` is the question to the user.

Its tests run with a server that is made up, and install into folders that they make themselves. **Nothing in the
repository has updated an app that was really installed, from a real server.** Try the whole way on each system you ship
before you rely on it.

Two things the package does not bring:

- **An HTTP client.** The app provides `updater.Transport`, a service that opens a URL, reads it piece by piece and
  closes it. No layer for it ships here.
- **A publishing command.** You write `latest.json` and sign it with the functions of the package.

## The feed

`latest.json` says what there is. It lies next to its signature, `latest.json.sig`:

```blood
test "a signed manifest offers a newer version" (_seed: u64) {
    provide { std.sys.Random.Fixed } {
        let key = updater.SecretKey.generate()?
        let manifest = """
            {"id":"com.example.notes","version":"1.1.0","platforms":{"linux-x86_64":
            {"url":"notes.tar.gz","size":3,"sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}}}
            """
        let signature: Vec<u8> = []
        signature.push_str(updater.sign(key, manifest))
        let config = """
            {"id":"com.example.notes","version":"1.0.0","url":"https://example.com/notes/latest.json",
            "publicKey":"${key.public().to_base64()}"}
            """
        let feed = updater.Config.parse(std.bytes.of_str(config))?.feed()?
        let found = feed.check(manifest, .Some(signature), "linux-x86_64", .Everyone)?
        assert found is .Some(update) && update.version == "1.1.0"
        assert feed.url == "https://example.com/notes/latest.json"
    }
}
```

The hash is the SHA-256 of the archive, `updater.sha256(bytes)`. Keep the secret key out of the repository and out of
the app. The signing code uses `std.crypto`, which has not been audited.

## The app's configuration

The file updater.json ships as an asset of the app, next to the program on Linux and in `Contents/Resources` on macOS. So what
may update the app is fixed when it is packaged. Set one of `github` (`owner/repo`, for its releases) and `url`.

| Key | Meaning |
|---|---|
| `id`, `version` | the app and the version that runs |
| `name` | the app's name, for the prompt |
| `github` or `url` | where the manifest is |
| `publicKey` | needed with `url`; with it unsigned manifests are refused |
| `channels` | other manifests by name, such as `beta` |
| `source`, `allowHttp` | `"runtime"` to name the feed in code; plain HTTP only then |

In an app made with `blood-native`, write `[updater]` in `app.toml`, with `github`, or `url` and `public_key`.
`app.About.settings().updater` is then this configuration, with the app's id, name and version.

## Check, download, install

<!-- blood: in fn update(config: [u8], dir: str) -> Option<str> needs { updater.Transport, std.sys.Fs, std.sys.Clock, std.sys.Process, std.sys.Env } fails { updater.Error, std.sys.IoError } -->
```blood
let app = updater.Installation.current(config)
let feed = updater.Config.parse(config)?.feed()?
let .Some(update) = feed.look(updater.platform()?, .Everyone)? else { return .None }
let .Some(installed) = app else { return .None }
let got = update.download(dir, app, updater.Options {}, { _now => true })?
.Some(installed.install(got.archive)?)
```

It returns the program of the new version. Start it and quit. `download` waits for the network and `install` writes many files, so both belong into a
job. `dir` should be the app's own, such as `updates` in its data folder (see [Storage](storage.md)). A download that
breaks off goes on where it was. A patch from the running version is downloaded instead of the whole app when the feed
has one.

The archive is a `.tar.gz`, `.tar` or `.zip` that holds one folder or `.app`. For an app that is one file, such as an
AppImage, it is the new file itself.

`.Everyone` is for a check that the user asked for. For a check that the app runs by itself, pass
`.Install { id }` with the id from `updater.install_id(dir)`, so that a `rollout` in the manifest holds.

`Installation.current` finds no installation for a build that is run from its project, and `can_install` is `false` on
Windows: there the user gets the download's page.

## Ask the user

<!-- blood: new ask -->
```blood
pub struct State { pub stage: base.UpdateStage = .Ask }

pub enum Msg { Chose(base.UpdateAction) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let update = base.Update { app: "Notes", version: "1.1.0", current: "1.0.0", notes: "- Faster" }
    base.updater_prompt(mut v, "update", update, s.stage) { a => Msg.Chose(a) }
}
```

The app does the work and moves the stage on: `.Downloading { received, total }`, `.Ready`, `.Installing`, `.Failed(why)`.
`updater.Prompt` has the same steps without a view, and `updater.Preferences` remembers a skipped version.

## Platforms

| Platform | State |
|---|---|
| Linux | a folder or one file is replaced; tried in tests only |
| macOS | a `.app` is replaced; never run on a Mac |
| Windows | no installation: the user is sent to the download |
| iOS, Android | a host passes its own platform key; the stores install |
| Web | nothing to update |

## Traps

- Publish the archive before the manifest, or apps find a manifest whose archive is missing.
- A manifest of an older version is ignored, so publishing one does not take an update back. Publish a newer version.
