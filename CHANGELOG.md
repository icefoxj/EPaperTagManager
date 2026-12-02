# Changelog

All notable changes to ET-01 EPaperTagManager. The format follows [Keep a Changelog](https://keepachangelog.com/),
and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Confirmed on the tags (2026-12-02)

- Tag Studio 0.1.0 sends to tag A (2.9") and tag B (2.1"), and both refresh when it closes the link. The user
  reported "Tudo funcionando" ("everything works").

## [0.1.0] - 2026-12-02

The first release: Tag Studio for Windows, the CardputerZero app, and the libraries for other programs.

- The protocol, the orientation of both tags and the refresh on link close were confirmed on the user's two tags with
  the console app this project grew from; Tag Studio's Bluetooth code comes from it.
- The CardputerZero app is installed on a CardputerZero: its self-test passes there, and its scan finds both tags.
- **Not yet tried on a tag:** a send from Tag Studio and a send from the CardputerZero (`docs/design.md` §12).
  Both were checked against the simulated tag.

### Added

- **ET-01 Tag Studio** (Windows, WPF): an editor with text, rectangles, ellipses, lines, pictures, bars, pen, fill
  and eraser in black, white and red, plus properties, element order, placeholders with test values, templates,
  undo and redo. It also has the tag list editor, a 10 s scan, the test pattern, sending with progress, a simulated
  tag and a protocol log. The house mech look.
- **E-Paper Tags** (`et01`) for the M5Stack CardputerZero: a static arm64 binary and a `.deb` for the APPLaunch menu.
  Bluetooth goes through kernel sockets (mgmt and L2CAP ATT).
- **The `.eptag` design format** and its rendering rules (`docs/design.md` §5–§6), the same pixels in C# and C++
  (24 render fixtures).
- **Libraries:**
  - .NET: `EPaperTags.Core`, the core; `EPaperTags.Windows`, with `TagClient` to send in one call.
  - C++: `lib/eptag`, for Linux, with the `eptag` command and the `print_status` example (the HM-01 status-card
    concept).
- **Templates:** message, badge, price, shelf, status.
- **Docs:** the design contract, the library guide and the user manuals.
- **Downloads:** `TagStudio.exe` as one self-contained file (nothing to install), `eptag.exe` and the CardputerZero
  `.deb`, attached to each GitHub release. CI checks that the published `TagStudio.exe` starts.

### Changed

- The 2026-12-02 console app became `eptag.exe`, in English. Its Portuguese command and option names (`listar`,
  `texto`, `--nome`…) and the Portuguese keys of its `etiquetas.json` still work.
- The tag list moved to `%APPDATA%\EPaperTags\tags.json`.
- The solution and projects were renamed from `Etiquetas.*` to `EPaperTags.*`.

### Fixed (found on the first runs, 2026-12-02)

- Tag Studio closed with an error when a shape of another kind was drawn while one was selected, for example an
  ellipse after a rectangle. The PROPERTIES rows of the old element read the new one.
- A text clicked past the right edge of the drawing got a negative width.
- `eptag` and the CardputerZero app without the Bluetooth capabilities said "write to the management socket:
  Success" instead of how to grant them.
- The tags' address type defaults to `public`, which both tags report (it was `random`).

### Checked on the CardputerZero (2026-12-02)

- The package installs and sets the capabilities; the self-test passes on the device.
- The framebuffer, the keyboard device and the battery are found.
- A scan finds both tags with their advertised type, battery and firmware. Bluetooth had to be unblocked with
  `rfkill` first.

### Confirmed on the tags (with the console app, 2026-12-02)

- The upload protocol. Tag A (`NEMR92943940`, type `0033`): 40 parts. Tag B (`NEMR92129491`, type `410B`): 34 parts.
- The orientation of both tags.
- The refresh when the Bluetooth link closes.

[Unreleased]: https://github.com/icefoxj/EPaperTagManager/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/icefoxj/EPaperTagManager/releases/tag/v0.1.0
