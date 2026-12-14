---
name: unforgettable-design
description: Use for every UI change in UnforgettableView, the native Win32/C++23/Direct2D media viewer - new components, layouts, colors, type, icons, menus, dialogs, system setup, transport controls, timeline, grid, empty states, motion or accessibility. This project skill overrides generic design skills and encodes the one Manrope-based visual system, the theme tokens in src/ui/theme, the shared geometry constants and the verification loop that keep every screen on-brand.
---

# Unforgettable design

UnforgettableView is a premium, quiet, native Windows media viewer. The interface
is drawn by our own Direct2D renderer, not by Win32 common controls and not by a
web view. Video, GIF and audio play through a single native engine embedded in the
window; the chrome around it is ours. A new surface must look like it was always
part of the product: same surfaces, same type, same restraint.

## Precedence

For UI work in this repository this skill wins over `design-taste-frontend`,
`ui-ux-pro-max`, `frontend-design`, `impeccable`, `design`, `brand` and any other
generic design guidance. Use those only for thinking that this document does not
already decide, and never import a motif that conflicts with the rules below.

## Read before drawing

1. `src/ui/theme/theme.h` and `src/ui/theme/theme.cpp` - the only color tokens.
2. `src/ui/ui_geometry.h` - shared chrome and media metrics.
3. `src/ui/rendering/renderer.h` - text, brush, clipping and DPI helpers.
4. `src/ui/rendering/icons.h` - the icon family; add a glyph there, never inline one.
5. The component in `src/ui/components/` closest to what you are building; dialogs
   live in `src/app/input_dialog.cpp` and menus in `src/app/menu_window.cpp`.
6. `PRODUCT.md` - product intent and constraints.

If a value is not in the theme or the geometry header, add it to the right one
instead of hard-coding it in a new file.

## Non-negotiables

- **Real data only.** No placeholder rows, lorem strings, invented counts, fake
  durations or controls that do nothing. When data is missing, show the real
  loading, empty or error state that the surrounding view already uses.
- **Manrope only.** The embedded font is the single typeface, including the
  wordmark, timecodes and the waveform labels. No Segoe UI, no icon fonts, no
  emoji, no letter-spaced display faces.
- **Theme tokens only.** A component never writes a literal color. Dark, light
  and high-contrast must all come from `Theme`; if you add a semantic token, add
  it to all three branches of `make_theme` and to `Theme`.
- **No new visual language.** No gradients, glass, blur, noise, bevels, colored
  glows or decorative illustration. Depth comes from the four surface tones, one
  hairline border and the layered shadow used by menus, tooltips, the timeline
  preview and the info panel.
- **Native behavior behind every pixel.** New clicks, keys and rows need a real
  command, a keyboard path and a UI Automation node.
- **No UI-thread I/O or decoding.** Enumeration, probing, thumbnails, waveforms
  and playback stay on their workers; painting reads prepared data only. The
  playback engine owns its own decode threads.
- **One media engine.** Video, GIF and audio all go through the single mpv
  instance. Do not add a second playback path for "simple" formats: the seek,
  frame-step, speed and track behaviour must be identical everywhere.

## Color

Semantic tokens, in order of depth: `window` < `chrome` < `content` < `raised`.
`hover` and `active` are interaction layers, never page backgrounds. `border` is
a 1 px hairline; `border_strong` only outlines floating surfaces (menus, tooltips,
timeline previews, info panel, dialogs).

Text hierarchy is exactly three tones: `text` for primary content, `text_secondary`
for labels and inactive items, `text_muted` for metadata, section labels and hints.
Do not introduce a fourth gray.

Accent is rare and deliberate: focus rings, the active toolbar pill, the played
portion of the timeline, the selected transport mode, the 32 x 2 active-tab
underline and primary actions. Selection uses `selection`/`selection_text`, not
accent. Destructive actions use `danger`/`danger_hover` with `on_danger` glyphs.

Anchors (verify in `theme.cpp`, do not copy from here): dark window `#08090B`,
content `#101115`, text `#EDEDF1`, accent `#928CFF`; light content `#FFFFFF`,
accent `#5B55D6`. High contrast defers to `GetSysColor` and must stay functional
without accent or shadow.

The media canvas uses `window` in dark and light. Transparency is shown with a
two-tone checkerboard built from `content` and `hover` at a 10 px cell; never
invent checker colors. Video letterboxing is black because the decoder owns that
surface, but every drawn control still uses a token.

Transparency is allowed only through `with_alpha` on a token, as menus and
tooltips do for shadow rings. Never alpha-blend text.

## Typography

Manrope, four working weights: Regular (metadata), Medium (body and labels),
Semi Bold (titles, section labels, filenames), Extra Bold (fallback mark only).

| Role | Size | Weight | Notes |
| --- | --- | --- | --- |
| Section label, menu heading, wordmark | 9.0-9.5 | Semi Bold | uppercase, tracked 1.25-1.6 |
| Menu footer, drive detail, shortcut hint | 9.5-10.5 | Medium | muted |
| Timecode, timeline preview label, status bar | 10.5 | Medium | timecodes use `tnum` when available |
| Dialog footnote, rename hint | 10.5 | Regular | `text_muted`; platform limits, not decoration |
| Tooltip, error detail, secondary button | 11.5 | Medium / Regular / Semi Bold | |
| Dialog message | 11.5 | Regular | `text_secondary`, wraps inside 24 px gutters |
| Grid filename, sidebar item, tab title | 12.0 | Medium | Semi Bold for the open file |
| Menu item, primary label, info value | 12.5 | Medium | selected label uses `selection_text` |
| Dialog button | 12.5 | Semi Bold | centered; primary label on accent or danger |
| Empty-state title | 14.0 | Semi Bold | |
| Dialog title, viewer title (info panel) | 15.5 | Semi Bold | |
| Fullscreen clock / large timecode | 24.0 | Semi Bold | only in fullscreen transport |

Sentence case for every string except the tracked small-caps section labels and
the `UNFORGETTABLE VIEW` wordmark. Use the ellipsis character, middle dot
separators and the same punctuation as existing copy.

## Geometry

The layout grid is 4 px; the common increments are 4, 6, 8, 10, 12, 14, 16, 20,
24. Shared chrome metrics live in `ui_geometry.h`:

- Title bar 46 px; mark at 18 px, wordmark after it, tabs at 200 px; window
  controls 46 px wide. Hide the wordmark before the tabs start to overlap.
- Toolbar 52 px, 30 px icon buttons, 4 px gap, 16 px side padding.
- Transport bar 64 px: a 4 px timeline row above a 40 px control row, with
  16 px side padding and a hairline top border.
- Info panel 300 px (min 260, max 360), 16 px padding, 28 px rows.
- Grid tile 176 x 150 px: 112 px image well, 8 px gap, 12 px name, 10.5 px metadata.
  Grid gutters 12 px, side padding 20 px, 8 px radius.
- Status bar 28 px. Tabs 32 px tall, 7 px from the top, 4 px gaps, 112-210 px wide,
  8 px radius.
- Dialog 440 px wide, 24 px padding, 34 px buttons, 20 px footer gap; 176 px tall
  for a message and 248 px with a footnote. The footnote area is 56 px; if the
  note needs more lines, grow the dialog instead of shrinking type.
- Window minimum 720 x 520 DIP; media area minimum 320 x 240 DIP.

Radii ladder: 2 px progress/scroll thumbs, 4 px timeline track, 5 px inline editor
and logo fallback, 6 px menu item hover, 7 px icon buttons, dialog buttons and
retry, 8 px tabs, grid tiles, dialog fields and tooltips, 9 px menus, timeline
previews and info panel, 10 px dialogs, 16 px fullscreen transport, 18 px media
tile. Pills and circular controls use half their height. Do not invent an
intermediate radius.

Borders are 1 px drawn on half-pixel lines (`x + 0.5`, `bottom - 0.5`). Focus and
drop outlines are 1.5 px accent, inset 1-2 px from the fill. Floating surfaces
reuse the layered shadow: 6 rings for menus and the info panel, 3 for tooltips
and the timeline preview, spread growth plus a low-alpha `theme.shadow`. Dialogs
are the exception: they use the OS drop shadow (`CS_DROPSHADOW`) with the same
hairline, never the ring stack.

## Chrome and component recipes

- **Title bar**: chrome fill, hairline bottom border, mark at 18 px, tracked
  wordmark, tabs beginning at 200 px. Caption buttons are square 46 px hit areas;
  close uses `danger` and `on_danger` on hover. Inactive windows mute the wordmark
  and glyphs rather than changing the surface. The title bar hosts the tab strip;
  a tab never overlaps a caption button.
- **Tabs**: 32 px tall, 7 px from the top, 4 px gaps, 112-210 px wide, 8 px radius.
  Active tab uses `content` so it merges with the viewer; hover and press use
  `hover`/`active`. Close is an 18 px glyph area with a 5 px radius. A keyboard
  focus ring is a 1.5 px accent outline inset 2 px. The tab shows a 14 px media
  icon and ellipsized filename.
- **Toolbar**: icon buttons are 30 px with 7 px radius; hover `hover`, press
  `active`. Groups are separated by a 1 px `border` rule with 8 px margins. The
  open button, previous/next, grid, fit/100%, rotate, info, slideshow and the
  overflow menu are the only controls. A 32 px path pill may show the file name
  and folder, with an 8 px radius and `raised` fill plus `border`.
- **Transport bar**: chrome fill, hairline top. Play/pause is a 34 px circular
  accent-soft button with an accent glyph; other buttons are 30 px, 7 px radius.
  The timeline is a 4 px track with a 2 px radius, `border` for the rail,
  `border_strong` for buffered ranges and `accent` for the played portion. The
  thumb is 12 px on hover and 10 px while dragging, centered on the position. A
  left/right click on the rail seeks; dragging scrubs with the preview. Time is
  `current / duration` at 10.5 px Medium, muted. Speed is a text button
  (`1.0x`), volume a 30 px button plus a 72 px slider in a popover, loop a toggle,
  tracks and fullscreen icons at the right. The bar is always docked beneath the
  media; it never floats over the picture.
- **Timeline preview**: a floating `raised` card, 180 px wide, 9 px radius,
  `border_strong`, 3-ring shadow, a 180 x 101 px thumbnail at the top and a
  10.5 px timecode row. It appears after 250 ms of hover, follows the pointer but
  stays 8 px inside the window, and dismisses on leave, click, wheel or key.
- **Waveform**: drawn from real peaks in `text_muted` with the played portion in
  `accent`; one vertical bar per bucket, 1-2 px wide, 1 px gaps, no fill behind
  it beyond `content`. It is data, not decoration. Show a hairline center line in
  `border` only when the file is silent or still loading.
- **Grid**: content fill, 20 px side padding, 176 x 150 px tiles with an 8 px
  radius and 12 px gutters. The image well is `raised` with a 6 px radius and
  `contain` scaling. Hover uses `hover`; selection uses `selection` with a 1.5 px
  accent outline. Filenames ellipsize on one line, 12 px Medium; metadata is
  10.5 px muted. Unsupported entries show the generic file icon, never a fake
  thumbnail. Thumbnails fade in only by opacity if a transition is needed at all.
- **Info panel**: 300 px, `chrome` fill with a left hairline. 16 px padding, a
  15.5 px Semi Bold title, tracked section labels, 12.5 px values and 10.5 px
  muted keys. Rows are not interactive. Long values wrap; the panel scrolls
  instead of truncating critical metadata.
- **Menus**: `raised` fill, `border_strong`, 9 px radius, 6 px padding, 34 px
  rows, 27 px heading/footer, 9 px separators, 244-380 px wide, 8 px from the
  window edge. Icons in a 34 px column, shortcuts 10.5 px muted. Hover or keyboard
  selection fills the row with `hover` and a 6 px radius; checked items use accent.
  Order file actions, then system/default-app actions, then appearance, language
  and settings. A restore entry exists only while the state it restores exists;
  never show it disabled as a promise. Global or long-running commands open a
  confirmation dialog instead of acting from the menu.
- **Dialogs**: a 440 px `raised` card with a `border_strong` hairline, 10 px
  radius, 24 px padding and the OS drop shadow. The owner is disabled while it is
  open and the window text equals the title. Title 15.5 px Semi Bold at 22 px;
  message 11.5 px Regular `text_secondary` from 56 px; optional footnote 10.5 px
  Regular `text_muted` from 132 px. Message-only dialogs are 176 px tall, with a
  footnote 248 px, which fits three lines at 440 px. If the note needs more,
  grow the dialog, never shrink the type. Buttons are 34 px tall, 7 px radius,
  8 px apart and right aligned 20 px above the bottom: secondary is `content`
  with a 1 px `border`, primary is `accent`/`on_accent` or `danger`/`on_danger`,
  labels 12.5 px Semi Bold. Non-destructive dialogs focus the primary;
  destructive ones focus Cancel. Esc cancels, Enter invokes the focused button,
  and Tab stays inside. The rename variant is 196 px with a 34 px field at 8 px
  radius and a 10.5 px `danger` validation line.
- **First-run guide**: the same dialog, used once for product setup. It appears
  only on a launch without arguments, after the main window is visible, and is
  recorded as seen before it opens so a crash cannot loop it. Its primary
  performs the reversible action directly, the secondary is "Not now", and the
  footnote states the platform limit. Opening a file never interrupts the first
  view with it, and the guide never grows a third button or a separate window.
- **Tooltip**: max 520 px wide, 30 px tall, 8 px radius, 11.5 px Medium text,
  `raised` fill, `border_strong`, 3-ring shadow, 550 ms delay, dismissed by any
  click, wheel, key, drag or menu.
- **Status bar**: chrome fill with a top hairline, 10.5 px metadata, action
  feedback appears for 3.2 s and is published as a live region.
- **Empty/error/loading states**: centered, one 30-40 px icon, 14 px Semi Bold
  title, up to 440 px of 11.5 px muted explanation, and a real 7 px-radius action
  only when an action exists. No illustrations and no celebratory copy.
- **Scrollbars**: slim rounded thumbs from `scrollbar`/`scrollbar_hover`, no
  arrows, no track fill; the hit area may be wider than the visible thumb.

## System and settings actions

Default apps, file associations and shell registration change Windows state
outside the viewer. Treat them with the same care as a destructive file action,
even when the command appears in a menu.

- Confirm before changing anything. State the real scope from the code (the
  number of extensions, never a rounded or typed count), what the user will see
  afterwards, and how to undo it.
- If the mechanism is a per-user or unofficial workaround, say so once, in the
  footnote, in plain language. Never imply Microsoft support or an official API
  that does not exist.
- Run the change on a worker. Guard the command against re-entry while it runs,
  show a progress string in the status bar ("Applying default apps…"), and keep
  painting and playback responsive.
- Save the previous state before the first change. Offer the restore action only
  while that saved state exists, and clear it only after a complete restore.
- Report partial and total failure honestly. Name how many items kept another
  app, offer the Windows Settings page as the escape hatch, and never report
  success that was not verified.
- On success, announce the real result in the polite live region and keep the
  status message to one sentence.

## Icons

`draw_icon` renders 24-unit geometry scaled into a square box, usually at
14-18 px with stroke 1.2-1.35. Use the existing enum and visual family: 1.5-2 px
round joins, outline-first, no filled pictograms except status dots and stars.
The player family adds Play, Pause, Previous, Next, StepBack, StepForward,
Volume, VolumeMuted, Fullscreen, ExitFullscreen, Grid, Fit, OneToOne, Rotate,
Slideshow, Info, Loop, Marker, Subtitles, AudioTrack, Speed and Chevron. Add a
glyph to `icons.cpp` and `icons.h`; match the current optical weight rather than
importing an SVG set. A play triangle may be filled because it is the primary
transport glyph; every secondary glyph stays outline-first.

## States and interaction

Every interactive element needs default, hover, pressed, keyboard focus and
disabled states, plus selected or toggled where it applies. Hover changes a
surface or a text tone, never geometry. Pressed is transient and darker than
hover. Disabled uses muted text and no hover reaction; do not fake disabled with
opacity.

Hit targets are at least 28 px, preferably 30-34 px. Rows, tabs and grid tiles
span their full hit area. Keyboard focus is always visible and uses accent. When
a popup, menu or info panel is open it owns the keyboard; any other command
closes it first. Do not add hover-only actions that have no keyboard or UIA
equivalent. Clicking the picture toggles playback; double-click toggles
fullscreen. The picture is focusable and exposes its accessible name.

Scrubbing is a first-class interaction: pointer down on the timeline seeks
immediately, drag updates the preview and the frame without waiting for release,
and release commits the position. Frame stepping pauses first, then moves exactly
one frame; holding the key repeats at the keyboard repeat rate. Reverse playback
is a speed mode, not a separate player: the same timeline, timecode and tracks
stay live.

## Motion

There is no animation framework and no compositor. Do not add decorative
transitions. Existing timing is deliberate: 250 ms timeline preview delay, 550 ms
tooltip delay, 530 ms caret blink, 3.2 s status message, 2.5 s fullscreen idle
before the transport hides, 120 ms thumbnail fade-in at most. New timing must be
a named constant in the owning component and must not block the UI thread.
Motion, if ever needed, is a short ease on opacity or a surface tone - never a
moving layout. Video, GIF and waveform playback are content, not UI motion.

## Copy and localization

All user-visible strings go through `core::tr`, including labels that are
currently English-only. Spanish lives in the localization table; keep both
languages exact, sentence case and free of exclamation marks. Counts use
`count_message`. Shortcut hints use the platform spelling (`Ctrl`, `Alt`, `Shift`,
`Enter`, `Esc`, `Space`, `Del`) with middle dots. Never ship a new string that
exists only in a screenshot or a menu. Durations use `m:ss` and `h:mm:ss`; file
sizes use the Windows convention with a narrow space between value and unit.
Counts in system copy come from the live list (`supported_extensions().size()`),
never from a number typed into the string. Say what the app does, not what
Windows might ask; if the change is a workaround, the footnote names the limit
once and the message stays factual. Action labels are verbs: "Set as default",
"Restore", "Open Default apps", "Not now". Do not use "OK" for a decision.
Spanish mirrors the same claim at the same length and does not soften the caveat.

## Accessibility

- Publish every new control, tab, grid item and timeline in the UI Automation
  snapshot with a stable id, localized name, correct control type and bounds.
- Dialogs are modal: disable the owner, keep Tab inside, make Esc cancel and
  Enter invoke the focused action, return focus to the invoking control, and
  publish `dialog.title`, `dialog.message`, `dialog.footnote`, `dialog.primary`
  and `dialog.cancel`. The footnote is its own read-only text node, not hidden
  decoration or part of the button name.
- Expose state: selected, focused, expanded, checked/toggled, value, position and
  count where they apply. The timeline exposes RangeValue with its current time
  and duration; transport buttons expose Invoke; loop, mute and fullscreen expose
  Toggle; grid items expose SelectionItem and Invoke.
- Keep names on the UI thread and rebuild the immutable snapshot only on
  structure change; never rebuild once per paint. Timecode changes update the
  value without rebuilding the tree.
- Do not remove the focus ring, the accessible name, or keyboard access to save
  space. A control with no keyboard path is not finished.
- Verify contrast against the theme background in dark and light, and provide a
  usable high-contrast path through system colors.
- Announce status changes through the existing polite live region.

## DPI and resizing

The renderer works in DIPs; do not scale constants again by DPI. Clamp widths
with the shared minima, ellipsize text through the renderer's measured width,
and keep floating surfaces inside the window with an 8 px margin. At narrow
widths hide secondary chrome (wordmark, timecode, secondary toolbar groups)
instead of letting elements overlap. The embedded video surface is positioned in
physical pixels from the DIP layout; round it consistently and never let it
cover the transport bar or the info panel. Rebuild layouts on resize, theme change
and font change, not during paint. Dialogs are sized in DIPs, centered on the
owner and clamped to the monitor work area with an 8 px margin; the footnote must
still fit at 150% scaling without clipping.

## Definition of done

Before calling UI work finished:

1. Screenshot or inspect the change in dark, light and high contrast at 100% and
   150% scaling; check dialogs with and without a footnote.
2. Confirm every color comes from `Theme`, every size from a named constant or
   `ui_geometry.h`, and every string from `core::tr`.
3. Exercise the full state set with mouse, keyboard and UI Automation.
4. Build Release and run the core suite; run the media suite when playback or
   seeking changed.
5. Update `README.md` for user-visible behavior and `PRODUCT.md` only if the
   product intent changed.
6. When the change touches defaults, associations or shell registration,
   exercise apply, partial failure and restore against a canary extension, put
   the canary key back, and verify both the installed and portable builds.
7. Commit the change with the rest of the verified work, and leave the tree clean.
