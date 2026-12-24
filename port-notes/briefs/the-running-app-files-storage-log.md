# Findings for the-running-app-files-storage-log

(No plan was written for this package, only these findings.)

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **No log at all: no file, rotation, level variable or crash record** (useful, missing). An app that panics leaves no app.log; nsh writes the panic to a rotating 5 MiB log.
  nsh: crates/nsh-engine/src/logging.rs:99. Ours: would belong in packages/appdata and app/.

- **Storage is not wired into a running app: no own writer thread, cross-process watch or web localStorage** (essential, missing). Only the two Android checks/examples open StorageFile; an app gets no storage opened, saved off the UI thread or flushed for it, and the web prefix nsh:<id>: (local_storage.rs:2) has no counterpart.
  nsh: crates/nsh-engine/src/storage.rs:454. Ours: packages/appdata/storage_file.blood:61.

- **StorageFile.save writes and syncs on the calling thread** (useful, behaves differently). A slow disk stalls the app's loop on each save by the time of an fsync (or of rewriting the whole file); nsh returns at once.
  nsh: crates/nsh-engine/src/storage.rs:454 and :524 (a writer thread of its own). Ours: packages/appdata/storage_file.blood:93 and :219-232.
