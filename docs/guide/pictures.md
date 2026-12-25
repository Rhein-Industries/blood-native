# Pictures

`v.image` shows a picture from a file or from a `data:` URL. [Pictures and fonts](../pictures-and-fonts.md) shows pictures
that the app has in memory, how loading is told, and a picture of what shows.

```blood
pub fn portrait(mut v: native.View<bool>) {
    v.image("ada", native.Image { uri: "assets/ada.png", fit: .Cover }, style.new().size(96.0, 96.0).rounded(48.0).clip(), "Ada Lovelace")
}
```

The last argument is what a screen reader says. Leave it out for decoration, and the picture is hidden from it.

## Where the picture comes from

- **A file path.** A relative path is read from the folder in which the app was started, which is often not the folder
  of the program. Android also takes `asset:name` for the assets of the app.
- **A `data:` URL**, plain or base64. This is how to show bytes that the app has, such as a download:

```blood
pub fn as_url(bytes: [u8]) -> str { "data:image/png;base64,${std.enc.base64_str(bytes, .Standard)}" }

test "bytes become an address" {
    let png: [u8; 2] = [1u8, 2u8]
    assert as_url(png) == "data:image/png;base64,AQI="
}
```

The desktop hosts do not fetch web addresses. Fetch with `net` ([Networking](../networking.md)), keep the URL in the
state, and show it. A long URL in the state is copied with each update, so keep large pictures as files. In the
browser, `uri` is the `src` of an image element, so a web address works there.

## Size and fit

Without a size, a picture takes its own: one pixel for one point, or divided by `density` (`2.0` for an `@2x` file).
With only one of width and height, the other follows the shape of the picture. A picture that cannot be read takes no
room of its own, so give it a size if the layout must hold.

`fit` says how it fills a box of another shape: `.Contain` (default), `.Cover`, `.Fill`, `.None` or `.ScaleDown`.

| Field of `native.Image` | What it does | Where |
|---|---|---|
| `fit`, `density` | as above | all hosts |
| `tint` | paints the shape of the picture in one color, for icons | all hosts |
| `size` | how large it is by itself, where you know that before it is loaded | |
| `at` | which part shows of a picture that is larger than its box | GTK; the others center it |
| `hard_pixels` | keeps the pixels of a small picture square | GTK |
| `blur` | meant to blur the picture inside its box | no host yet; `style.new().blur(4.0)` blurs the whole node |

## Formats

PNG and JPEG are read on every host. Which others are read depends on the system's decoder, and SVG in particular is
not portable: the Windows and Android decoders that the hosts use do not read it. For icons, use the package `icons`
with `base.icon`, which draws them itself and takes the text color.

## A file that changes

A node asks for its picture again only when `uri` changes. If the app writes new bytes to the same path, it has to
change the address too, for example with another file name.

## To know when it has loaded

`base.avatar` shows initials or an icon until its picture is there, and when it cannot be read. For pictures of your
own the event is `native.Input.Loaded`; see `base/avatar.blood` for how a component asks for it.

The package `images` has models for loading, caching and fitting pictures, and no component uses it yet.
