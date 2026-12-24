# CLAUDE.md

Guidance for Claude Code when working in this repository.

## The project

EPaperTagManager (unit code **ET-01**) designs pictures for Bluetooth e-paper tags and sends them to the tags:
**Gicisky / PICKSMART** (black, white and red) and **Poshiji PSJ-213** (black, white, red and yellow; the XTE protocol
of hass-ble-esl). It has four parts, all sharing one design format (`.eptag`) and one set of
rendering rules (`docs/design.md` §5–§6):

- `src/EPaperTags.Core`: the .NET core library (profiles, encoders, both upload protocols, simulated tags, design
  format, renderer, fonts, PNG, the tag list). It has no Windows APIs.
- `src/EPaperTags.Windows` + `src/EPaperTags.Cli`: WinRT Bluetooth, WIC pictures, `TagClient`, and `eptag.exe`.
- `src/TagStudio`: **ET-01 Tag Studio**, the WPF app (editor, tags, log).
- `lib/eptag`: the same core in **C++14**, Linux Bluetooth through kernel sockets, and the `eptag` command.
- `cardputerzero/`: **E-Paper Tags** (`et01`), the M5Stack CardputerZero app, built on `lib/eptag`.

The project grew from a console app (commit `e5e055c`, 2026-12-02, in European Portuguese) that confirmed the protocol
on the user's two tags. Its Bluetooth code moved into `EPaperTags.Windows`; its commands live on in `eptag.exe`, with
the Portuguese command and option names kept as aliases.

Public repository: https://github.com/icefoxj/EPaperTagManager (branch `master`).

## Language

**All project material is in English:** docs, code, comments, identifiers, file names, commit messages and the text in
the apps. The user talks in Brazilian Portuguese; answer in Portuguese, but keep everything committed in English.

## User requirements (do not break without asking)

From the request (2026-12-02): "Vamos criar 2 projetos, sempre seguindo o UI dos outros projetos que estamos fazendo:
1- App Windows para gerenciar as tags e-paper 2 - App para Cardputer Zero, também para gerenciar as tags. Preciso ser
capaz de carregar uma imagem, criar a imagem (usando 3 cores - preto, branco e vermelho), editar e carregar no e-paper
tag. Preparar também uma library para que outros apps possam também enviar imagens para as tags de modo fácil (por
exemplo, o HiMonitor rodando no cardputer, envia a cada 5 minutos o status da impressão. Não precisa fazer ainda, é
só para ilustar o conceito)".

1. **A Windows app** that manages the tags: Tag Studio.
2. **A CardputerZero app** that manages the tags, in the launcher's menu like HM-01 and SP-01.
3. **In both apps:**
   - load a picture;
   - create a picture in **three colours: black, white and red**;
   - edit it;
   - send it to a tag.
4. **A library for other apps** to send pictures easily. HM-01 on the CardputerZero sending the print status every
   5 minutes is the example, **a concept only**: document it (`docs/library.md`, `lib/eptag/examples/print_status.cpp`),
   but do not change CrealityHiMonitor.
5. **The house UI**, as in the other apps:
   - graphite / grey / **yellow #FFCC00**, never orange, never pink;
   - red-orange #FF5533 only for warning lines and labels; red for faults;
   - `ET-01` knocked out of a yellow title band, with hazard stripes drawn as polygons;
   - 45° cuts and the chamfered stroke font.
6. **Poshiji tags** (2026-12-23): "O programa também deve aceitar as tags da POSHIJI, modelo PSJ-213". Everywhere:
   Tag Studio, `eptag.exe`, `lib/eptag`, `eptag` and the CardputerZero app. The protocol is hass-ble-esl's XTE
   (`docs/design.md` §3.2). The user has two: `37391910AD37` and `37391610591C`.
7. **Four colours** (2026-12-23): "Essa tag nova tem 4 cores. O programa precisa ser ajustado". This extends
   requirement 3: designs use **black, white, red and yellow**. A colour the tag lacks becomes its other colour, else
   black (§6.1), so the same design goes to every tag. Yellow is in both apps and both libraries.

This is an app, not a kit: no CAD, website page, theory course or cost workbook. Ask before adding them.

## Current phase: 0.2.1 released (2026-12-24)

0.2.0 added the Poshiji PSJ-213 and yellow (below, "0.2.0"); 0.2.1 retries a Linux link that was not set up.
The 0.1.0 state follows first.

- **Confirmed on the tags**, with the console app (2026-12-02):
  - the protocol;
  - the orientation of tag A (`NEMR92943940`, type `0033`, 2.9" 296 × 128) and tag B (`NEMR92129491`, type `410B`,
    2.1" 250 × 128, 122 rows visible);
  - the refresh when the link closes.
- **Tag Studio sends to tag A and tag B** (2026-12-02, after the 0.1.0 release): the user sent to both and
  reported "Tudo funcionando" ("everything works"). The tags refreshed, so the Windows link-close checks
  (4, 6, 8 s) work.
- **Not yet tried on hardware:** on the CardputerZero, a send and the app's own screens and keys. The list is
  `docs/design.md` §12.
- **Installed on the user's CardputerZero** (Ice01Zero, 2026-12-02, `dpkg -i` over SSH):
  - `postinst` set the capabilities, and `et01 --selftest` passes there (186 checks);
  - `--info` found the framebuffer (320 × 170 RGB565, stride 640), the `tca8418c` keyboard and the battery;
  - `eptag list` found both tags, after `sudo rfkill unblock bluetooth`: the radio was soft-blocked.
  - The scan showed what Windows never did: both tags advertise their type, battery and firmware, and both report
    LE public addresses (§3).
- **Checked by tests:**
  - .NET: 140 core tests (reference vectors made by the sources' own code, the protocol against the simulated tag,
    renderer, format, tag list) and 27 Tag Studio tests (the view model, gestures outside the drawing, the real window offscreen).
  - C++: 51 tests, 850 checks. They include the 24 render fixtures, pixel for pixel against the C# renderer, passing
    with WSL g++, aarch64 under qemu and MinGW 6.3.
  - The CardputerZero app: `et01 --selftest`, 186 checks on the host and as the arm64 binary under qemu. The `.deb`
    is 732 KB and the stripped static binary 1.8 MB.
- The look is checked by the screenshots in `docs/img/`: Tag Studio's `--screenshot` PNGs, and the CardputerZero's
  `et01-*.png` from `build.sh --previews` (2×, byte-identical between runs).
- The vector scripts in `tools/vectors` were moved to `references/` paths and English keys but **not re-run** since
  (cloning the reference repositories was refused in the session that moved them). Run them when convenient: the
  vectors must come out byte-identical. The XTE vectors were run (2026-12-23, `gen-references.py xte`, hass-ble-esl
  `6a4db85` in `references/hass-ble-esl`, with the FilamentRecycler venv): the old ones came out identical.

### 0.2.0: Poshiji PSJ-213 and yellow (2026-12-23)

- **On the tags, from Windows:**
  - `eptag.exe list` found both PSJ-213 (device 140, firmware 4.0.2, battery 100 %);
  - `eptag.exe test --tag 37391910AD37`: MTU 517, 3164 bytes in 3 blocks, start and end answered, 1.1 s (the
    black-white-red test pattern, before yellow existed);
  - **Tag Studio sent to a PSJ-213 in four colours** and the user reported "A tag funcionou corretamente". The tag
    was not in `tags.json`: the type came from its advertisement. Which of the two tags was not recorded.
- **On the CardputerZero** (2026-12-23): 0.2.0 installed with `dpkg -i` over SSH; `et01 --selftest` passes there
  (200 checks); `eptag list` found all four tags, the two PSJ-213 with type, battery 100 % and firmware 4.0.2.
- **First send from the CardputerZero** (2026-12-24, `eptag send --tag 37391610591C --test`): MTU 247, 3546 bytes
  in 3 blocks, 1.1 s, start and end answered; the kernel dropped the link 2.0 s after the socket closed. The first
  attempt failed at the connection with `ENOSYS` (HCI status with no errno, likely 0x3E); `LinuxBle::connect` now
  tries the same address once more (0.2.1). The tag showed the test pattern correctly (asked, the user said "Sim").
- **0.2.1 on the CardputerZero** (2026-12-24): installed with `dpkg -i`; self-test 200 checks there; the scan finds
  all four tags.
- **Not yet seen:** slow mode on a real tag; a send from the app's SEND on the CardputerZero; a PickSmart send
  from the CardputerZero. The list is `docs/design.md` §12.
- **Checked by tests:** .NET 221 core tests and 28 Tag Studio tests; C++ 75 tests, 1157 checks, 29 of 29 fixtures
  identical on WSL g++ 13.3, aarch64 under qemu and MinGW 6.3; `et01 --selftest` 200 checks on the host and under
  qemu.

## Commands

```bash
# .NET (warnings are errors); EPTAG_WRITE_FIXTURES=1 rewrites testdata/render (then rerun the C++ tests)
dotnet build EPaperTags.slnx
dotnet test EPaperTags.slnx

# Tag Studio, and its screenshots for docs/img (the app exits after writing the PNG)
src/TagStudio/bin/Debug/net11.0-windows10.0.19041.0/TagStudio.exe [file.eptag] [--tab design|tags|log]
TagStudio.exe --screenshot docs/img/tagstudio-design.png --tab design --design templates/status.eptag --select 1

# release/TagStudio.exe: one self-contained file, always the latest build (see "Releases")
dotnet publish src/TagStudio -c Release -p:PublishProfile=Release

# C++ library: tests, host and static arm64 eptag, qemu tests (WSL Ubuntu-24.04)
wsl -d Ubuntu-24.04 -u root -- bash -lc "cd /mnt/e/GitHub/EPaperTagManager && bash lib/eptag/build.sh"
bash lib/eptag/build.sh --mingw          # Git Bash, MinGW gcc 6.3: the portable core and its tests

# eptag (Windows or Linux): list, text, image, design, test; --simulate runs a simulated tag, --no-send only draws
eptag design templates/status.eptag --tag NEMR92943940 --set percent=47 --simulate --verbose
eptag.exe test --type PSJ-213 --simulate --verbose      # a simulated Poshiji tag (Linux eptag also needs --tag)

# XTE reference vectors (hass-ble-esl in references/hass-ble-esl; any Python with tools/vectors/requirements.txt)
/e/GitHub/FilamentRecycler/.venv/Scripts/python -I tools/vectors/gen-references.py xte

# The CardputerZero app (WSL: g++, g++-aarch64-linux-gnu, dpkg-dev, qemu-user or qemu-user-static)
wsl -d Ubuntu-24.04 -u root -- bash -lc "cd /mnt/e/GitHub/EPaperTagManager && bash cardputerzero/build.sh"
#   CXX=g++ bash cardputerzero/build.sh       host build + self-test (build/host/et01)
#   bash cardputerzero/build.sh --previews    docs/img/et01-*.png and packaging/et01_100.png
#   ET01_PREVIEW_EXTRA=<dir> ... --previews   19 more layout states (overlays, confirm, toasts, errors), to check only

# On the device (over SSH; the binary is not on PATH, eptag is)
/usr/share/APPLaunch/bin/et01 --info | --keytest | --selftest
```

- After a visible change to the CardputerZero app (`ui.cpp`, `gfx.*`, `mechfont.*`), run `build.sh --previews`,
  look at the PNGs and commit them with the code. The Read tool may serve a cached image for a path it read before:
  copy the file to a new name to check it.
- Install steps, every screen and the keys: `docs/manual/cardputerzero.md`.

## Layout

```
src/EPaperTags.Core/     Imaging (RgbaImage, TagBitmap, quantizer, transforms, PNG, PictureFile), Codec (profiles,
                         type decoder, catalogue, encoder; TagType, XteCatalog, XteEncoder), Protocol (packets,
                         uploader, simulated tag; XtePackets, XteUploader, SimulatedXteTag), Advertising (PickSmart,
                         XteAdvertisement), Registry (tags.json), Text (TTF reader, mech glyphs), Designs (format,
                         JSON, quick designs, templates), Rendering (raster, text, image, Canvas, DesignRenderer)
src/EPaperTags.Windows/  Bluetooth (scanner, WinRT transport), Imaging (WIC), TagClient, tags.json (built-in list)
src/EPaperTags.Cli/      eptag.exe
src/TagStudio/           App, MainWindow, ViewModels (MainViewModel + .Editor/.Properties/.Tags partials, Rows),
                         Controls (TagCanvas, Chrome, MechText, MechFont), Themes (Mech.xaml, Studio.xaml), Assets
tests/                   EPaperTags.Tests (vectors, protocol, renderer, fixtures), TagStudio.Tests (editor)
lib/eptag/               include/eptag (public headers), src, linux (mgmt, ATT, simulated ATT, LinuxBle), tools
                         (cli, main), examples (print_status), test, third_party/stb, build.sh
cardputerzero/           src: app (state machine, keys, editing), ui (every screen, the icon), files, radio (worker
                         thread: LinuxBle or SimBle), platform (framebuffer, evdev keyboard, battery, clock),
                         gfx + mechfont (from SP-01), selftest, previews, main; packaging/ (control, copyright,
                         postinst, .desktop, icon); build.sh
templates/               message, badge, price, shelf, status (.eptag, 296 × 128)
fonts/                   Barlow Semi Condensed, Chakra Petch (OFL) and their SHA-256
testdata/                vectors (from the sources' code; hass-xte-* from hass-ble-esl), render (fixtures written
                         by the C# tests)
tools/                   embed_fonts.py (fonts_data.inc), vectors/ (regenerate the reference vectors)
docs/                    design.md (the contract), library.md (for programmers), manual/ (for users), img/
```

## Design rules

- **One format, one renderer, two languages.** C# and C++ must draw the same pixels.
  - A change to the format or to a rendering rule goes into `docs/design.md`, `EPaperTags.Core` and `lib/eptag` in
    the same piece of work.
  - Then rewrite the fixtures (`EPTAG_WRITE_FIXTURES=1 dotnet test`) and run the C++ tests on every toolchain.
  - The arithmetic rules that keep them identical are in §6.10: doubles, no fused multiply-add
    (`-ffp-contract=off`, and `-msse2 -mfpmath=sse` on 32-bit x86), and rounding written out.
- **Pictures inside designs are PNG**, opaque, at most 1024 px a side, made by `PictureFile.ToDesignPng` (area
  average). Both decoders read PNG the same way; JPEG decoders differ.
- **The tags are never changed:** commands 04 (cancel), 40 (settings) and 19 (change address) stay unimplemented.
  The Poshiji side sends only start, blocks and end.
- **Inks:** white, black, red, yellow (`Ink` 0–3; `Paint` White 0, Black 1, Red 2, None 3, Yellow 4). The fit rule
  (§6.1) is applied at drawing time and again before encoding (`ForColors` / `forColors`). A canvas has both colour
  flags on by default: a black-and-white canvas needs **both** off (`Red = false` alone means a black-white-yellow
  tag). In the paint layer a yellow pixel is red (3) in `data` plus a bit in the `yellow` mask.
- **The tag list is the source of a tag's type.** Windows saw no type in the PickSmart tags' advertising. The
  CardputerZero's scan does show it (tag A `4033`, tag B `410B`), but sends still use the list's. A type is a
  PickSmart hex code or a Poshiji model name (`PSJ-213`). A Poshiji tag always advertises its model (device 140 =
  PSJ-213, seen on Windows too), so a tag missing from the list is sent to with the advertised type. Built-in
  entries are tag A and tag B. All four tags report **LE public** addresses: `address_type` defaults to `public`.
  A Poshiji tag's name is its address, bytes reversed.
  - Windows: `%APPDATA%\EPaperTags\tags.json`, written on first use.
  - Linux: `~/.config/et01/tags.conf`.
  - A list in the old `etiquetas.json` format (Portuguese keys) is still read.
- **Mech look:**
  - Graphite `#15171A` / `#1F2328`, grey `#A7ABB1`, yellow `#FFCC00`.
  - Red-orange `#FF5533` as lines and labels only; red for faults.
  - Hazard stripes are polygons.
  - Text on yellow is dark graphite.
  - Light parts are grey, never white.
  - Tag Studio's theme comes from LineStudio (LF-01); the CardputerZero's drawing from SP-01 / HM-01.
- **E-paper colours on screen:** paper `#F4F1E8`, ink `#16181B`, red `#C8102E`, yellow `#E3B505` (darker than the
  house yellow, so the two are not confused). These are screen colours only; the payload is two bit planes
  (PickSmart) or 2 bits a pixel (XTE).
- **Tag Studio** is MVVM with CommunityToolkit.Mvvm and no source generators.
  - The canvas shows the rendered bitmap (what the tag will show), never a WPF drawing of the elements.
  - Row edits coalesce into one undo step per field.

## Keep in sync

- **Version:** `Directory.Build.props` `<Version>`, `lib/eptag/include/eptag/version.h` (the CardputerZero's
  `build.sh` reads it for the binary and the `.deb`), the README status line, `CHANGELOG.md`.
- **Format and rendering:** `docs/design.md` §5–§6 ↔ `EPaperTags.Core/Designs` + `Rendering` ↔ `lib/eptag/src`
  `design.cpp` + `render.cpp` ↔ `testdata/render`.
- **Profiles and protocol:** `Codec/` + `Protocol/` ↔ `lib/eptag` `profile` + `encode` + `protocol` ↔ §3, §11.
- **Poshiji catalogue:** `Codec/XteCatalog.cs` ↔ `lib/eptag/src/profile.cpp` `xteCatalog()` ↔ §3.2 ↔ the type
  choices (Tag Studio's `Choices.Types`, the CardputerZero's TAG SETUP cycle).
- **XTE vectors:** `tools/vectors/gen-references.py` ↔ `testdata/vectors/hass-xte-*` ↔ `XteTests.cs` ↔
  `lib/eptag/test/test_xte.cpp`.
- **Inks:** `Ink` / `Paint` / `BitmapElement` values in C# ↔ `image.h` / `design.h` in C++ ↔ §5 ↔ the fixtures'
  `red=`/`yellow=` flags (`RenderFixtures.cs` ↔ `test_fixtures.cpp`).
- **Mech glyphs:** `Text/MechGlyphs.cs` ↔ `lib/eptag/src/font.cpp` (rewrite the fixtures after a change).
- **Built-in tag list:** `TagRegistry.BuiltIn` ↔ `src/EPaperTags.Windows/tags.json` ↔ `lib/eptag` `registry.cpp`
  ↔ the README and manual tables.
- **Templates:** `templates/*.eptag` are embedded in `EPaperTags.Core` (`Templates.Load`, Tag Studio's NEW list) and
  compiled into `et01` (`cardputerzero/build.sh` writes `templates.inc`); all are drawn for 296 × 128.
- **Fonts:** `fonts/*.ttf` ↔ the SHA-256 table in `fonts/README.md` ↔ `lib/eptag/src/fonts_data.inc`
  (`tools/embed_fonts.py`).
- **Tag Studio keys:** `MainWindow.xaml.cs` `OnKey` ↔ the tool captions in `MainWindow.xaml` ↔ the manual's keys
  table (`docs/manual/README.md` §9).
- **CardputerZero keys:** the key handlers in `cardputerzero/src/app.cpp` ↔ the HELP pages and footers in `ui.cpp`
  ↔ `docs/design.md` §10 ↔ `docs/manual/cardputerzero.md` §4–§7 and §12 ↔ the README key table. The self-test
  covers the key translation.
- **CardputerZero packaging:** `packaging/*` paths ↔ `build.sh` ↔ the manual's install section ↔ §10. The launcher
  entry is **E-Paper Tags**; the package is `et01-epaper-tags`.
- **eptag commands:** `Cli/Options.cs` ↔ `lib/eptag/tools/cli.cpp` ↔ `docs/library.md` ↔ `docs/design.md` §8 ↔ the
  CardputerZero manual §9.
- **Screenshots:** after a visible change to Tag Studio, regenerate `docs/img/tagstudio-*.png` and look at them.
- Record user-visible changes in `CHANGELOG.md` under `[Unreleased]`.

## Releases

- **`release/` always holds the latest `TagStudio.exe`** (user request, 2026-12-02: "Crie um diretório release e
  sempre coloque a ultima versão do executavel do Tag Studio nesse diretório").
  - After every change that reaches Tag Studio (the app, `EPaperTags.Core`, `EPaperTags.Windows`), build and test in
    Release, then publish: `dotnet publish src/TagStudio -c Release -p:PublishProfile=Release`.
  - It is one self-contained file (`src/TagStudio/Properties/PublishProfiles/Release.pubxml`), with nothing beside
    it. The folder is git-ignored: 74 MB a version would swell the history. Each version's file goes to its GitHub
    release.
  - Check that the published file starts; building and passing the tests is not enough (the WPF single-file bug in
    the profile's comment). Run it with `--screenshot <scratch>.png --tab design` and look at the PNG.
  - If the user has `release\TagStudio.exe` open, the publish fails: close its window with `CloseMainWindow` (never
    kill the user's process) and say so.
  - Publish again after the commit, so the file carries the committed revision (`ProductVersion` ends in the hash).
- **Versions:** annotated tags `vMAJOR.MINOR.PATCH` on `master`; stay on 0.x until the sends have run on the tags.
- **Before tagging:**
  - CI green, the smoke test of `TagStudio.exe` included;
  - the `CHANGELOG.md` section written: move `[Unreleased]`, update the compare links;
  - the version bumped everywhere in "Keep in sync".
- Pushing the tag runs `release.yml`:
  - it reruns `build.yml`;
  - it publishes the release with `TagStudio.exe`, `eptag.exe` and `et01-epaper-tags_<ver>_arm64.deb`, and the tag's
    CHANGELOG section as the notes. The job fails if the section or a file is missing.
- Commit and push only when the user asks; push straight to `master`.

## Gotchas

- **WPF dispatcher:** marshal with `Dispatcher.CheckAccess()` / `BeginInvoke`. Never compare
  `SynchronizationContext.Current` with a saved one: WPF makes a new instance per operation, and the comparison
  re-posted forever (the app hung at start).
- **Stale `TagStudio.exe`** processes lock the build output. Git Bash's `timeout` does not kill Windows processes:
  poll for the screenshot PNG, then `taskkill //IM TagStudio.exe //F` (TagStudio only; never Edge).
- **Screenshot mode** (`--screenshot`) answers every question with No/OK and writes `<png>.error.txt` on a failure
  instead of showing a dialog.
- **PROPERTIES rows belong to one element** (`_rowsFor`). They read and write it with casts, so they must never see
  another. A shape tool selects its new element at the press: the rows of the previous selection read the new
  element as the old type and threw (the 2026-12-02 crash, "a rectangle drawn outside the drawing"). Now
  `RefreshRowValues` rebuilds the rows when the selection moved, and `Set` writes only to `_rowsFor`.
- **`Application.Current` outlives its thread.** A test that builds the real window (`WindowTests`) leaves it set
  for the whole test process. The view model takes the application's dispatcher only when it is made on that thread;
  otherwise it runs inline.
- **The mech ComboBox template** does not support `IsEditable`: use non-editable combos with fixed choices.
- **Paths in the UI and docs:** show `%APPDATA%`, never the user's profile path.
- **The Bash tool mangles `\t`, `\e`, backticks and `${}`** in heredocs and inline Python: write scripts to a file or
  use the Edit tool.
- **`dotnet sln add`** failed on the `.slnx`: add projects to `EPaperTags.slnx` by hand.
- **WSL output through a pipe:** `wsl` prints its `.wslconfig` warning in UTF-16, so `grep` on the output says
  "Binary file matches" and hides the results. Pipe through `tr -d '\000' | grep -av wslconfig`, or write a log in
  WSL and read that.
- **`wsl -- bash -c '... $? ...'` expands `$` too early:** `wsl --` passes the command through a Linux shell first,
  so `$?` and `$PWD` are expanded before `bash -c` runs. Every exit code then reads 0, which looked like a bug in
  `eptag` (2026-12-02). Use `wsl -d Ubuntu-24.04 -u root -e bash -c '...'`, and `MSYS_NO_PATHCONV=1` from Git
  Bash so `/root/...` paths are not turned into Windows paths.
- **On the CardputerZero, `rfkill`, `getcap` and `setcap` are in `/usr/sbin`:** call them with the full path, or
  through `sudo`, whose path includes it. A plain `rfkill` says "command not found".
- **CardputerZero static build:** glibc is linked statically, so use numeric addresses only (no NSS); no D-Bus or
  BlueZ libraries (§13.3). `dpkg-deb` refuses a staging directory on a Windows drive, so `build.sh` stages in
  `mktemp -d`.
- **qemu on CI:** `ubuntu-latest` has no `qemu-user-static` package any more (the first CI run failed on it,
  2026-12-02). CI installs `qemu-user`; both build scripts take `qemu-aarch64-static` or `qemu-aarch64`, and with
  `CI` set they fail instead of skipping the arm64 tests.
- **The launcher keeps reading the keyboard** while an app runs, and holding ESC sends SIGTERM. `et01` saves the
  session on SIGTERM. The keyboard is never grabbed.
- **MinGW 6.3:** keep `lib/eptag/src` C++14, with no `std::to_string`, no `%lld` and no threads. Linux headers
  belong only in `lib/eptag/linux/ble_linux.cpp`; `mgmt`, `att` and `att_sim` are portable so they are tested on
  Windows too.
- **The reference repositories** (`references/`, git-ignored) hold other people's code. They are read and run only to
  make the vectors, never copied into the project.

## The CardputerZero

- Linux on a Raspberry Pi CM0, screen 320 × 170 RGB565 on `/dev/fb0`, keyboard through evdev (`tca8418`).
- The package installs `/usr/share/APPLaunch/bin/et01`, its `.desktop` and icon under `/usr/share/APPLaunch`, and
  the link `/usr/bin/eptag`; `postinst` runs `setcap cap_net_admin,cap_net_raw+ep` (dpkg does not keep file
  capabilities).
- The APPLaunch launcher reads the keyboard while an app runs: ESC on TAGS returns to the menu, and holding ESC ends
  the app.
- It reaches the network over Wi-Fi only; install with `dpkg -i` over SSH.
- The SSH password is used for the session only (`sshpass` in WSL) and is stored nowhere. Never install an SSH key.
- **Check the device's identity before installing.** Another Raspberry Pi on the LAN answers SSH with the same login.
  Look for `/usr/share/APPLaunch` and a 320 × 170 `/dev/fb0` first.
- Never send anything to the user's 3D printer (HM-01 is only the library's example).
