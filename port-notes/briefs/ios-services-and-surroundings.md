# Findings for ios-services-and-surroundings

(No plan was written for this package, only these findings.)

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **iOS VoiceOver state words follow the system language, not the app's** (marginal, behaves differently). An app that sets its own language to Japanese on an English phone: nsh speaks checked/expanded in Japanese, ours in English.
  nsh: crates/nsh-platform-ios/src/state_words.rs:1-8. Ours: mobile/ios/uikit_access.m:94.
