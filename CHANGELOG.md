# Changelog

All notable changes to ET-01 EPaperTagManager. The format follows [Keep a Changelog](https://keepachangelog.com/),
and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.2.1] - 2026-12-24

The first send from the CardputerZero, and a second connection attempt on Linux.

### Confirmed on the tags

- 2026-12-23: 0.2.0 installed on the CardputerZero; its self-test passes there (200 checks), and `eptag list` finds
  all four tags, the two PSJ-213 with their type, battery and firmware.
- 2026-12-24: **the first send from the CardputerZero:** `eptag send --tag 37391610591C --test` sent the test
  pattern to a PSJ-213 (MTU 247, 3546 bytes in 3 blocks, 1.1 s; the tag answered the start and the end). The tag
  showed the pattern correctly: asked, the user answered "Sim" ("yes").
- 2026-12-24: 0.2.1 installed on the CardputerZero; its self-test passes there, and its scan finds all four tags.

### Fixed

- Linux (`eptag`, the CardputerZero app): when the radio hears the tag but the link is not set up, the connection
  is tried once more. The first send from the CardputerZero failed so, with "Function not implemented" (the kernel's
  `ENOSYS` for an HCI status it has no errno for); the message now says what happened.

## [0.2.0] - 2026-12-23

The Poshiji PSJ-213 tags and yellow as a fourth ink.

### Confirmed on the tags

- 2026-12-02: Tag Studio 0.1.0 sends to tag A (2.9") and tag B (2.1"), and both refresh when it closes the link. The
  user reported "Tudo funcionando" ("everything works").
- 2026-12-23: `eptag.exe list` finds the user's two Poshiji PSJ-213 (device 140, firmware 4.0.2, battery 100 %).
  `eptag.exe test --tag 37391910AD37` sent the test pattern: MTU 517, 3164 bytes in 3 blocks, and the tag answered
  the start and the end as expected, in 1.1 s.
- 2026-12-23: **Tag Studio sends to a PSJ-213 in four colours.** The tag was not in the tag list, so its type came
  from its advertisement. The user reported "A tag funcionou corretamente" ("the tag worked correctly").
- **Not confirmed yet:** a send from the CardputerZero (`docs/design.md` §12).

### Added

- **Poshiji PSJ-213 tags** (2.13", 250 × 122, black, white, red and yellow), in Tag Studio, `eptag.exe`, the C++
  library, `eptag` and the CardputerZero app. They speak the XTE protocol of hass-ble-esl (`docs/design.md` §3.2):
  2 bits a pixel, run-length coded, sent in blocks of up to 1211 bytes over the service `00002760-…`. The other
  Poshiji models in hass-ble-esl's catalogue (PSJ-266, PSJ-290, PSJ-420, PSJ-750) have profiles too.
  - A Poshiji tag advertises its model and battery, so it can be sent to before it is in the tag list. A type is
    now a PickSmart code (`0033`) or a Poshiji model (`PSJ-213`) everywhere: the tag lists, `--type`, TAG SETUP.
  - After a failed upload to a Poshiji tag, the next one to it writes smaller pieces, more slowly.
  - Simulated Poshiji tags in both languages, and reference vectors made with hass-ble-esl's own code
    (`testdata/vectors/hass-xte-*`), including a four-colour one.
- **Yellow, a fourth ink.** Designs can use yellow everywhere black, white and red go: fills, strokes, text,
  backgrounds, bars and the paint layer (`"yellow"` in the format, which stays at version 1).
  - A colour the tag lacks becomes its other colour, else black: on tag A and tag B yellow is drawn red; on a
    black-white-yellow tag red is drawn yellow; on a black-and-white tag both are black (`docs/design.md` §6.1).
  - Pictures: a new YELLOW option keeps strong yellows (R and G above 170, B below 128) yellow on a tag with yellow.
  - The paint layer stores yellow as a mask beside its pixels, so files written before still read the same.
  - Tag Studio: a yellow swatch and key **4**; the inks are a 2 × 2 grid. CardputerZero: key **4** in PAINT, yellow in
    every colour field, the picture's YELLOW field.
  - The test pattern has a yellow block on a tag with yellow.
  - On screen, e-paper yellow is `#E3B505`.
- **CardputerZero:** the battery column shows a Poshiji tag's percentage. TAG SETUP for a tag only the scan heard
  starts with the type it advertises, and ESC adds the tag to `tags.conf`.

### Changed

- C++ library: `Ble::connect` takes the protocol (`profile.protocol()`); a program with its own `Ble` must pass it on.
- Both libraries: a canvas and the render options have a yellow flag beside the red one, on by default
  (`Canvas(w, h, background, red, yellow)`, `RenderOptions.For(profile)` / `renderOptionsFor(profile)`). A
  black-and-white canvas now needs both flags off.
- Tests: .NET 221 core tests and 28 Tag Studio tests; C++ 75 tests and 1157 checks, with 29 render fixtures pixel for
  pixel against C# on WSL g++, aarch64 under qemu and MinGW 6.3; the CardputerZero self-test has 200 checks.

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

[Unreleased]: https://github.com/icefoxj/EPaperTagManager/compare/v0.2.1...HEAD
[0.2.1]: https://github.com/icefoxj/EPaperTagManager/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/icefoxj/EPaperTagManager/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/icefoxj/EPaperTagManager/releases/tag/v0.1.0
