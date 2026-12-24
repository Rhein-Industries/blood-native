# Findings for core-looks-texts-pictures-native-element

(No plan was written for this package, only these findings.)

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **An app cannot show bytes or a pixel buffer it holds: no host knows Memory keys, and native.Image takes only a path or data: URL** (useful, missing). The URI from Memory.add_rgba given to v.image shows nothing.
  nsh: crates/nsh-core/src/image.rs:60-110 (ImageData, from_rgba). Ours: native/node.blood:58-61.

- **select-none does not keep a text out of a selectable area** (useful, missing). Inside selectable, a text styled select-none (the doc example's 'Updated' label, or line numbers) is highlighted and copied: only Some(true) is read, lines_in excludes only hidden-from-readers, pressable and inert texts.
  nsh: crates/nsh-platform-linux/src/selectable_view.rs:216; website/elements/text-selection.md (Texts that stay out). Ours: native/letters.blood:26; base/selectable.blood:382-389.

- **Copy takes hidden spans, ignores a span's own copy text, and puts U+FFFC for holes** (useful, defect). In selectable, Ctrl+A then Ctrl+C on spans 'Price ', a hidden span 'SECRET', ' 5' gives 'Price SECRET 5' (nsh: 'Price  5'). A formula span with copies '$x^2$' copies its shown letters. v.mixed('Ask {chip} about it') copies 'Ask \u{fffc} about it'. A single selectable text on GTK copies the label text, so hidden words and the ellipsis of a middle-cut path are copied instead of what `copies` says (bn_wire.h:1037 says no host has it).
  nsh: crates/nsh-core/src/text.rs:957 (copied_text); crates/nsh-core/src/selection.rs:100 (copied drops U+FFFC). Ours: native/texts.blood:40 (text_of joins span.text); native/letters.blood:32; native/mixed.blood:37; desktop/host/gtk_content.c:429.

- **No way to say that a text continues the one before it, and no anchor/focus keys of list items** (marginal, missing). An app that draws a wrapped line of code as two texts gets a line break in the copy where nsh joins them; a selection across list messages does not say which items its ends are in.
  nsh: crates/nsh-core/src/selection.rs:141 (continues) and :911 (ends). Ours: packages/textview/selection.blood (Line has no such flag).
