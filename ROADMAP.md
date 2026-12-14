# Roadmap

This is the direction the project is heading, not a promise of dates. Things move faster
when someone reports a real file that fails; issues with a sample and a reproduction are the
strongest input.

## Now — 0.1.x

- **Stability.** Fix crashes, wrong durations, frames that do not match the timeline and
  settings that do not survive a restart.
- **Packaging.** winget manifest in review; Scoop bucket published; `SHA256SUMS.txt` on every
  release; release notes copied from the changelog.
- **Documentation.** Installation, FAQ and the decision log kept in step with the code.
- **Tests.** More coverage for the association code, UTF-8/text helpers and the media type
  table, so a refactor cannot silently drop a format.

## Next

- **Truly portable settings.** A portable build that keeps `settings.ini` next to the
  executable when that file (or a marker) exists, instead of sharing `%LOCALAPPDATA%`.
- **Settings migration.** A stored schema version, so an upgrade can move old values forward
  instead of falling back to defaults.
- **Large folders.** Keep the grid responsive past tens of thousands of files and make
  cancellation immediate when the user changes folders.
- **Performance budget.** A repeatable measurement for cold start, first frame and thumbnail
  latency, used in CI so regressions are visible.
- **More samples.** A small, redistributable test set covering the formats the viewer claims,
  starting with RAW, 10-bit video and HDR.

## 1.0

The release that ends the 0.1.x caveat in the README:

- The supported-format list stops changing without a deprecation note.
- Settings survive every upgrade; the file format is documented.
- Installer, portable ZIP and uninstall are tested on clean Windows 10 and 11 machines.
- The security policy has a published process and a response record.
- Accessibility and keyboard navigation are checked with a screen reader, not only by hand.

## Not planned

- Editing, conversion, tagging or library management. The viewer shows files; it does not
  rewrite them.
- Accounts, sync, cloud storage or telemetry.
- A plugin system. Every format stays on the same playback and decode paths.

## How an item moves up

1. Someone reports it with a file, a screenshot or exact steps.
2. It is reproduced on a supported Windows version.
3. It gets an issue and, when small enough, the `good first issue` label.
4. It lands with a test or a documented manual check.

The [decision log](docs/DECISIONS.md) records the choices behind the architecture; this file
records what comes next.
