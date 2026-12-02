# ET-01 EPaperTagManager

Tools to design pictures for **Gicisky / PICKSMART Bluetooth e-paper tags** in their three colours (black, white and
red) and send them to the tags, with no access point, no official app and no change to the tags' firmware:

- **ET-01 Tag Studio** — a Windows app: design, edit, import pictures, paint, and send to a tag.
- **E-Paper Tags (`et01`)** — the same for the **M5Stack CardputerZero**, an app in its launcher menu.
- **Libraries** for other programs — .NET (`EPaperTags.Core` + `EPaperTags.Windows`) and C++ (`lib/eptag`, Linux) —
  and the command lines `eptag.exe` (Windows) and `eptag` (Linux). A design made in Tag Studio can be filled in and
  sent by another program, for example HM-01 putting a 3D printer's status on a tag every 5 minutes
  (`docs/library.md`).

![Tag Studio](docs/img/tagstudio-design.png)

**Status: 0.1.0 (2026-12-02).** The protocol, the orientation of both tags and the refresh on link close were
confirmed on tag A and tag B with the console app this project grew from (2026-12-02). Tag Studio and the
CardputerZero app are built and tested against a simulated tag, but neither has sent to a real tag yet. The
CardputerZero app is installed on a CardputerZero: its self-test passes there, and its scan finds both tags
(`docs/design.md` §12). The libraries' renderers are
pixel-identical in C# and C++ on 24 test fixtures.

## The parts

| Part | Where | What |
| --- | --- | --- |
| .NET core | `src/EPaperTags.Core` | Tag profiles, encoder, upload protocol, simulated tag, the `.eptag` design format and its renderer, PNG, fonts, tag list |
| Windows library | `src/EPaperTags.Windows` | Bluetooth through WinRT, pictures through WIC, `TagClient` (send in one call) |
| Windows command line | `src/EPaperTags.Cli` | `eptag.exe`: list, send a design, text, picture or test pattern |
| Windows app | `src/TagStudio` | **ET-01 Tag Studio** (WPF, the house mech look) |
| C++ library | `lib/eptag` | The same format, renderer and protocol in C++14; Bluetooth through Linux kernel sockets; the `eptag` command |
| CardputerZero app | `cardputerzero/` | **E-Paper Tags**: static arm64 binary and `.deb` for the launcher |
| Design files | `templates/` | message, badge, price, shelf, status (296 × 128, scaled for other tags) |
| Docs | `docs/` | `design.md` (the contract), `library.md` (for programmers), `manual/` (for users) |

## The two tags

| Tag | Name | Type | Screen | Confirmed on the tag |
| --- | --- | --- | --- | --- |
| A | `NEMR92943940` | `0033` | 2.9" BWR, 296 × 128 | test pattern upright with type `0033` (rotation 90°, no mirror, no compression); 40 parts, no resends |
| B | `NEMR92129491` | `410B` | 2.1" BWR, 250 × 128, the top 122 rows seen | test pattern upright with type `410B` (rotation 270° with mirror); 34 parts, no resends |

The type comes from the tag list (`%APPDATA%\EPaperTags\tags.json` on Windows, `~/.config/et01/tags.conf` on Linux),
which starts with these two. Windows saw no manufacturer data from the tags. The CardputerZero's scan does see it:
tag A advertises `4033` (`0033` with a compression bit the catalogue ignores), tag B `410B`, with their battery
voltage and firmware. Both report an LE public address (2026-12-02).

## Build and test

Windows, with the .NET 11 SDK:

```powershell
dotnet build EPaperTags.slnx          # warnings are errors
dotnet test EPaperTags.slnx           # 140 core tests (reference vectors, renderer, fixtures) + 27 Tag Studio tests
src\TagStudio\bin\Debug\net11.0-windows10.0.19041.0\TagStudio.exe
```

One self-contained `TagStudio.exe` in `release/` (nothing to install; the folder always holds the latest build and
is not in the repository): `dotnet publish src/TagStudio -c Release -p:PublishProfile=Release`. Each
[GitHub release](https://github.com/icefoxj/EPaperTagManager/releases) has `TagStudio.exe`, `eptag.exe` and the
CardputerZero's `.deb`.

The C++ library and the Linux `eptag` (WSL Ubuntu 24.04 with `g++`, `g++-aarch64-linux-gnu`, `qemu-user` or `qemu-user-static`;
MinGW gcc 6.3 builds the portable part on Windows):

```bash
bash lib/eptag/build.sh          # tests (incl. the C# render fixtures), host eptag, static arm64 eptag, qemu tests
bash lib/eptag/build.sh --mingw  # Git Bash on Windows: the portable core and its tests
```

The CardputerZero app (same WSL tools plus `dpkg-dev`):

```bash
bash cardputerzero/build.sh              # static arm64 et01, its 186-check self-test under qemu, the .deb
bash cardputerzero/build.sh --previews   # docs/img/et01-*.png and the launcher icon
```

## The CardputerZero app

![E-Paper Tags on the CardputerZero](docs/img/et01-design.png)

**E-Paper Tags** is in the CardputerZero's launcher menu. It does what Tag Studio does, from the keyboard:

- the tag list and a scan;
- a design editor with properties, element order, placeholders and undo;
- a paint layer in the three inks;
- pictures and designs from `~/et01/`, and the five templates;
- the test pattern and tag setup;
- sending, with the steps and the parts on screen.

It opens and saves the same `.eptag` files as Tag Studio. The package also installs `eptag` as a command.

Install it with `apt install ./et01-epaper-tags_<version>_arm64.deb` over SSH. The manual is
`docs/manual/cardputerzero.md`: install, every screen, troubleshooting, the full key table.

The keys are those of the launcher's own screens:

- **F / X / Z / C are arrows**, and so are the arrow keys. The other letters are commands, and **H** shows the keys
  of the current screen.
- **ESC goes back**: on TAGS it returns to the launcher.
- In a text field every key types; Enter keeps the text and ESC cancels.

| Screen | Main keys |
| --- | --- |
| TAGS | Enter design · R scan · S send · P test pattern · T tag setup · O open · N new |
| DESIGN | arrows move (M: resize, Shift: 8 px) · Tab next element · Enter properties · A add · L list · V values · D duplicate · Backspace delete · U / Y undo / redo · P paint · I picture · W save · K fit to the tag · S send |
| PAINT | arrows cursor · Space pen · 1 2 3 inks · 0 eraser · B brush · L line · K fill |

## Using it

- **Tag Studio:** `docs/manual/README.md` — the editor (tools, inks, properties, elements, values), templates, the
  tag list and the test pattern, sending, the log, troubleshooting, keys.
- **Command line (Windows):**

  ```powershell
  eptag list
  eptag test --tag NEMR92943940 --preview test-A.png
  eptag text "HELLO|!SALE 50%" --tag NEMR92129491
  eptag image photo.png --tag NEMR92943940 --dither
  eptag design templates\status.eptag --tag NEMR92943940 --set percent=47 --set state=PRINTING
  eptag test --type 410B --no-send --preview test-B.png      # no Bluetooth
  eptag text "HELLO" --type 0033 --simulate --verbose         # a simulated tag: the packets
  ```

- **From another program:** `docs/library.md` (.NET `TagClient`, C++ `eptag::send`, the HM-01 status-card concept).

## How it works

The protocol was cross-checked in four open sources: atc1441's web uploader, fpoli/gicisky-tag, eigger/hass-ble-esl
and OpenEPaperLink.

1. Service FEF0. FEF1 takes the commands and notifies the answers; FEF2 takes the picture.
2. `01` → the tag answers `01 F4 00` (244-byte messages, so 240-byte parts). Wait 0.2 s after enabling the
   notifications; try `01` up to 3 times.
3. `02` + size (uint32 LE) + `00 00 00` → `02 00`.
4. `03` → the tag asks `05 00` + part number; each part goes to FEF2 as the number (uint32 LE) + up to 240 bytes.
   The same part asked again is resent; at the 6th request in a row the upload gives up.
5. `05 08` = done; another `05 xx` = an error.
6. **The tag refreshes only when the Bluetooth link closes** (seen on tag A). Windows closes it only when no program
   holds the tag: after a send the libraries wait up to 18 s and check that it closed.

The picture is drawn landscape (the *drawing*), reduced to black, white and red, turned and mirrored for the panel
(the *scan canvas*) and encoded row by row, most significant bit first: a white plane (1 = white) then a red plane
(1 = red). The design format, the rendering rules and the twelve points where the sources disagree (and what was
chosen) are in `docs/design.md`.

## Tests and reference vectors

`testdata/vectors` were made by the sources' own code: atc1441's `getPixelData` and `decodeTypes` run in Node, and
hass-ble-esl's and gicisky-tag's `encode_image` run in Python. The tests compare the encoder byte for byte with them.
`testdata/render` holds the render fixtures (designs and the pixels the C# renderer draws, written with
`EPTAG_WRITE_FIXTURES=1 dotnet test`), which the C++ tests compare with their own pixels.

To make the vectors again, clone the sources into `references/` (not part of the repository):

```powershell
git clone --depth 1 https://github.com/atc1441/atc1441.github.io.git references/atc1441
git clone --depth 1 https://github.com/fpoli/gicisky-tag.git references/gicisky-tag
git clone --depth 1 https://github.com/eigger/hass-ble-esl.git references/hass-ble-esl
git clone --depth 1 --filter=blob:none --sparse https://github.com/OpenEPaperLink/OpenEPaperLink.git references/openepaperlink
node tools/vectors/gen-atc1441.mjs
python -m venv tools/vectors/.venv
tools/vectors/.venv/Scripts/python.exe -m pip install -r tools/vectors/requirements.txt
tools/vectors/.venv/Scripts/python.exe -I tools/vectors/gen-references.py
```

## Known limitations

- Not yet tried on hardware (the list is in `docs/design.md` §12):
  - Tag Studio's sends, and the Windows link-close check (pauses of 4, 6 and 8 s);
  - on the CardputerZero: a send, and the app's screens and keys (its scan, screen, keyboard device and battery
    are checked).
- An MTU of at least 247 is needed; with less, the upload stops with an error.
- Windows connects only to unpaired tags it saw in a recent scan, so every send starts with a scan (up to 8 s).
- Not supported: 4-colour (BWRY) tags, true QuickLZ compression (7.5" and 10.2") and the 2.1" TFT. The yellow of BWY
  tags would use the second plane but is untested.
- Commands 04 (cancel), 40 (settings) and 19 (change address) are left out on purpose, so the tags are never changed.

## Typing order

From what depends on nothing to what depends on everything, for anyone who studies the code by typing it. The
`.csproj` files were made with `dotnet new` and then adjusted.

1. **.NET core** (`src/EPaperTags.Core`): `Imaging/RgbaImage.cs`, `Imaging/TagBitmap.cs`, `Imaging/ImageTransforms.cs`,
   `Imaging/BwrQuantizer.cs`, `Imaging/PngCodec.cs`, `Codec/TagProfile.cs`, `Codec/TypeDecoder.cs`,
   `Codec/ProfileCatalog.cs`, `Codec/ImageEncoder.cs`, `Advertising/TagAdvertisement.cs`, `Protocol/ITagTransport.cs`,
   `Protocol/Packets.cs`, `Protocol/ImageUploader.cs`, `Protocol/SimulatedTag.cs`, `Registry/TagRegistry.cs`,
   `Text/TrueTypeFont.cs`, `Text/MechGlyphs.cs`, `Designs/Elements.cs`, `Designs/Design.cs`, `Designs/DesignJson.cs`,
   `Rendering/Raster.cs`, `Rendering/TextRenderer.cs`, `Rendering/ImageRenderer.cs`, `Rendering/Canvas.cs`,
   `Rendering/DesignRenderer.cs`, `Imaging/PictureFile.cs`, `Designs/QuickDesigns.cs`.
2. **Windows library** (`src/EPaperTags.Windows`): `tags.json`, `Imaging/WicImageDecoder.cs`, `Bluetooth/TagScanner.cs`,
   `Bluetooth/WinRtTagTransport.cs`, `TagClient.cs`.
3. **Command line** (`src/EPaperTags.Cli`): `Cli/Options.cs`, `Cli/CommandRunner.cs`, `Program.cs`.
4. **Tag Studio** (`src/TagStudio`): `Controls/Chrome.cs`, `Controls/MechText.cs`, `Controls/MechFont.cs`,
   `Themes/Mech.xaml`, `Themes/Studio.xaml`, `App.xaml`, `App.xaml.cs`, `ViewModels/Rows.cs`,
   `ViewModels/MainViewModel.cs`, `ViewModels/MainViewModel.Editor.cs`, `ViewModels/MainViewModel.Properties.cs`,
   `ViewModels/MainViewModel.Tags.cs`, `Controls/TagCanvas.cs`, `MainWindow.xaml`, `MainWindow.xaml.cs`
   (`Assets/make_icon.py` draws the icon).
5. **.NET tests**: `tests/EPaperTags.Tests/GoldenFiles.cs`, then the `*Tests.cs` files and `RenderFixtures.cs`;
   `tests/TagStudio.Tests/EditorTests.cs`.
6. **C++ library** (`lib/eptag`, each header before its source): `version.h`, `base64`, `json`, `image`,
   `src/area_average.h`, `imageio`, `profile`,
   `advert`, `encode`, `protocol`, `sim`, `registry`, `font` (with `fonts_data.inc` from `tools/embed_fonts.py`),
   `design`, `render`, `client`, `eptag.h`; then `linux/mgmt`, `linux/att`, `linux/att_sim`, `linux/ble_linux`;
   `tools/cli`, `tools/main.cpp`; `examples/print_status.cpp`; `test/check.h` and the tests.
7. **CardputerZero app** (`cardputerzero/src`, each header before its source): `gfx`, `mechfont` (both from SP-01),
   `modes.h`, `files`, `radio`, `app`, `platform`, `ui`, `selftest.cpp`, `previews.cpp`, `main.cpp`; then
   `packaging/` (`control`, `copyright`, `postinst`, `et01.desktop`) and `build.sh`.

## Licence

MIT (`LICENSE`). The fonts in `fonts/` are under the SIL Open Font License 1.1 (`fonts/README.md`); stb in
`lib/eptag/third_party/stb` is public domain or MIT.
