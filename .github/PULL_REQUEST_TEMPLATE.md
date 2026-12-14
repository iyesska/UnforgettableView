## What does this change?

<!-- One or two sentences. Link the issue it closes, if there is one. -->

Closes #

## Why?

<!-- The problem this solves. If it is a bug, what was the wrong behaviour? -->

## How was it tested?

<!--
Be specific: which build, which Windows version, which files. For UI changes include a
screenshot or a short recording. For playback changes say which containers and codecs.
-->

- [ ] `scripts\build.ps1 -Configuration Release -Test` passes
- [ ] Tried it on a real window with real media
- [ ] Updated `CHANGELOG.md` under `Unreleased` (user-visible changes only)

## Checklist

- [ ] No fabricated data: loading, empty and error states reflect reality.
- [ ] No decoding, probing, enumeration or filesystem work on the UI thread.
- [ ] Playback still goes through the single mpv engine.
- [ ] User-visible strings go through `core::tr` (English key, Spanish translation added).
- [ ] Colors and metrics come from the theme and `ui_geometry.h`.
- [ ] The change is focused; unrelated refactors are separate pull requests.

## Screenshots or recordings

<!-- Drag files here. Delete this section if it does not apply. -->
