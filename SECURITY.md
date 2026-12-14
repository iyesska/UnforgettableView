# Security policy

## Supported versions

UnforgettableView is in the 0.1.x series. Security fixes land on the latest release; older
builds are not patched.

| Version | Supported |
| ------- | --------- |
| 0.1.x   | Yes       |
| < 0.1   | No        |

## Reporting a vulnerability

Please **do not open a public issue**.

Report privately through GitHub Security Advisories:

<https://github.com/iyesska/UnforgettableView/security/advisories/new>

Include, as far as you can:

- The version shown in **More → About** and your Windows build (`winver`).
- The file type or component involved (installer, shell integration, default-app
  registration, image decode, playback, settings).
- Steps to reproduce, and the impact you believe it has.
- A sample file if the issue needs one. Say whether it can be shared publicly.

You can expect an acknowledgement within a few days and a status update once the report is
reproduced. If the issue is confirmed, a fix and a release follow, and you are credited in
the advisory unless you ask not to be.

## Scope

UnforgettableView opens untrusted media files and writes per-user file associations. The
parts worth attacking are:

- **Media parsing**: images through WIC and the FFmpeg fallback, video/audio through libmpv.
  A malformed file must not crash the viewer or execute code. Issues that live in FFmpeg or
  mpv itself should be reported upstream as well, but tell us so we can update the bundled
  builds.
- **Path handling**: files opened from the command line, drag and drop, the folder scanner,
  rename and delete. No path traversal, no writing outside the settings directory, no
  following a link the user did not choose.
- **Shell integration and associations**: registry writes for Open with, the Explorer context
  menu and default apps. No elevation, no writes outside `HKCU`, no silent replacement of
  another app.
- **Settings**: parsing the local settings file. A corrupt file must fall back to defaults,
  not crash or load something unexpected.
- **Installer**: the per-user Inno Setup package and its uninstall path.

## Out of scope

- Crashes that require editing the settings file by hand or replacing a DLL next to the
  executable.
- Denial of service from extremely large local files opened by the user on purpose.
- Issues that require an attacker to already have code execution as the same user.
- Vulnerabilities in third-party libraries that are already fixed upstream and available in a
  newer build; report them so we can update, but the fix belongs upstream.

## Design commitments

- No telemetry, no analytics, no network requests.
- No elevation and no writes outside the current user's profile.
- Media is never modified silently; delete uses the Recycle Bin, rename is explicit.
- The default-app action records the previous choices and can restore them.
