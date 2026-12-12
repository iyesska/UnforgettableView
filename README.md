# UnforgettableView

**Every frame, right where you want it.**

A premium, lightweight viewer for Windows: images, video, GIFs and more. Built to open instantly, stay out of the way, and let you scrub and step through any video — including backwards, frame by frame.

## Status

**v0.0.0 — product definition.** The feature set, media engine and UI language are being decided before the first line of UI code is written. See the decision log in [`docs/decisiones.md`](docs/decisiones.md).

## Product principles

- **Native and fast.** No browser runtime. The viewer opens with the file and never makes the user wait for chrome.
- **Real data only.** No placeholder rows, invented counts or controls that do nothing. Loading, empty and error states are real.
- **Precise playback.** Seeking and frame stepping are the core feature, not an afterthought. Every supported container behaves the same way.
- **Keyboard first.** Every mouse action has a keyboard path, and every control is reachable and named through UI Automation.
- **Quiet by default.** No telemetry, no background services, no accounts. Local files only.

## Documentation

- [Decision log](docs/decisiones.md) — scope, engine and experience decisions as they are made.

## License

TBD.
