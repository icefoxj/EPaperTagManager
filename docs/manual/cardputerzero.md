# ET-01 manual: E-Paper Tags (CardputerZero)

E-Paper Tags (`et01`) is the M5Stack CardputerZero app of ET-01. From the keyboard it designs pictures for
Bluetooth e-paper tags, Gicisky / PICKSMART (black, white and red) and Poshiji PSJ-213 (black, white, red and
yellow), paints them, and sends them over Bluetooth. It opens and
saves the same `.eptag` designs as Tag Studio on Windows (`docs/manual/README.md`). The design format and the rules
behind it are in `docs/design.md`.

> Status (2026-12-02): installed on a CardputerZero. There, the self-test passes (186 checks), the screen, keyboard
> device and battery are found, and `eptag list` finds both tags. **The app's own screens and keys, and a send to a
> tag from the CardputerZero, are not checked yet** (`docs/design.md` §12). The pictures on this page come from the
> app's preview mode with the simulated tag (the SIMULATED chip at the top right). The signal levels in them are
> made up by the simulated tag, not measured.
> Version 0.2.0 (2026-12-23) knows the Poshiji tags and the yellow ink; 0.2.1 (2026-12-24) tries a connection
> again when the radio heard the tag but did not set the link up. The self-test has 200 checks; it passes on the
> host, under qemu and on the CardputerZero. There, `eptag list` finds both Poshiji tags with their type, battery
> and firmware, and `eptag send --test` sent the test pattern to one of them, which showed it correctly
> (2026-12-24). The app's own SEND has not been tried on a tag yet.

![E-Paper Tags, TAGS screen](../img/et01-tags.png)

## 1. What you need

- An M5Stack CardputerZero with M5Stack's Debian image and its APPLaunch launcher, on your Wi-Fi network.
- SSH access to it, to install the package.
- A tag within a few metres:
  - Gicisky / PICKSMART: its Bluetooth name starts with `NEMR` (for example `NEMR92943940`). Right after a new
    battery it may advertise as `PICKSMART` for a while.
  - Poshiji: its name is twelve hexadecimal digits, its address with the bytes reversed (for example `37391610591C`
    is `1C:59:10:16:39:37`).

## 2. Install

1. Get `et01-epaper-tags_<version>_arm64.deb`. It comes from a CI run's artifacts (Actions › Build ›
   *EPaperTags-cardputerzero*), or you build it yourself (§11).
2. Make sure the SSH host is your CardputerZero and not another Raspberry Pi with the same login. It must have
   `/usr/share/APPLaunch`, and a 320 × 170 framebuffer:

   ```bash
   ssh <user>@<cardputerzero> 'ls -d /usr/share/APPLaunch && cat /sys/class/graphics/fb0/virtual_size'
   ```

3. Copy the package and install it:

   ```bash
   scp et01-epaper-tags_<version>_arm64.deb <user>@<cardputerzero>:/tmp/
   ssh <user>@<cardputerzero> sudo apt install /tmp/et01-epaper-tags_<version>_arm64.deb
   ```

   `apt install` also installs `libcap2-bin`, the package's one dependency. `sudo dpkg -i` works too when
   `libcap2-bin` is already there; if it is missing, `dpkg -i` stops, and `sudo apt -f install` finishes the job.
4. **E-Paper Tags** shows up in the launcher's menu.

What the package installs:

- the app as `/usr/share/APPLaunch/bin/et01`, with its launcher entry and icon;
- `/usr/bin/eptag`, a link to the same binary, which then works as the command line (§9);
- Bluetooth permission without root. The install runs
  `setcap cap_net_admin,cap_net_raw+ep /usr/share/APPLaunch/bin/et01`. If that fails, it prints the command to run
  by hand.

Nothing else is needed: the Bluetooth code, the fonts and the templates are in the binary.

## 3. First start

![E-Paper Tags, splash](../img/et01-splash.png)

The first start writes the tag list `~/.config/et01/tags.conf` with the two known tags:

| Tag | Name | Type | Screen |
| --- | --- | --- | --- |
| Tag A | `NEMR92943940` | `0033` | 2.9", 296 × 128, black/white/red |
| Tag B | `NEMR92129491` | `410B` | 2.1", 250 × 128, of which the top 122 rows are seen, black/white/red |

The type comes from this list. The CardputerZero's scan does see the type the tags advertise (`eptag list` shows
it: tag A `4033`, tag B `410B`, a Poshiji PSJ-213 `PSJ-213`), but a send uses the list's. A tag that is not in the
list needs its type set in TAG SETUP (§7) before it can be sent to. For a tag the scan found, TAG SETUP starts with
the type it advertises: for a Poshiji tag, R on TAGS, select it, T, then ESC saves it with type `PSJ-213`. `eptag`
and any program built with the `eptag` library share this file.

The app keeps the open design and the selected tag between runs (§10).

## 4. Keys

The app has two key modes.

**Navigation** is used on every screen:

- F / X / Z / C are arrows, as on the launcher's own screens, and so are the arrow keys and Fn + `;` `.` `,` `/`.
- The other letters are commands, upper or lower case alike.
- **H**, `?` or `/` shows the keys of the current screen.
- **ESC** goes back. On TAGS it returns to the launcher. Holding ESC ends the app; the launcher does that.
- In a question box, Enter means yes and ESC means no.

**Text entry** opens when a field is edited:

- Every printable key types, including f, x, z and c.
- ← → move the cursor, ↑ goes to the start and ↓ to the end; Backspace deletes.
- **Tab** switches capitals on and off.
- **Shift+Enter** starts a new line (in a text element's text).
- **Enter** keeps the text and **ESC** cancels.
- Number fields take only digits, `-`, `.` and `,`.

![Text entry](../img/et01-entry.png)

The full key table is in §12.

## 5. TAGS

The first screen lists the tags in `tags.conf`, with the size, the signal and the battery after a scan (volts for a
PickSmart tag, percent for a Poshiji tag), and when each was last sent to. Tags the scan heard that are not in
`tags.conf` follow, marked "not in tags.conf: T sets its type". The box at the bottom describes the selected tag: its type, rotation, colours and number of parts.

- **R** scans for 10 s and adds the levels it hears.
- **Enter** opens the design editor.
- **S** sends the open design to the selected tag; **P** sends the test pattern (§7).
- **T** opens TAG SETUP.
- **O** opens a design, **N** starts a new one from a template.
- **Backspace** removes the tag from the list, after asking.

## 6. Designing

![DESIGN screen](../img/et01-design.png)

DESIGN shows the tag's picture at 1:1 (one tag pixel is one screen pixel), as the tag will show it. A dashed yellow
box marks the selected element. The status row at the bottom has:

- the element's number and type, and its text;
- its position and size;
- the mode (MOVE or SIZE) and the step (1 or 8 px).

**Choosing and moving:**

- **Tab** (or `]`) selects the next element and **Shift+Tab** (or `[`) the previous one. The design itself is in
  the cycle: select it to edit its name and background.
- The arrows move the element by the step, or resize it in SIZE mode. **M** switches between MOVE and SIZE, **G**
  between 1 and 8 px; Shift with an arrow always moves 8 px.
- **D** duplicates, **Backspace** deletes, **U** / **Y** undo and redo (30 steps).

**Properties.** **Enter** (or **E**) opens PROPERTIES, the fields of the selected element:

![PROPERTIES](../img/et01-props.png)

- ↑↓ choose a field; **Z** / **C** change its value.
- **Enter** moves a choice field (font, colour, alignment…) to its next value, and opens text entry for the others.
- **Tab** goes to the next element without closing the panel.

The fields are those of Tag Studio:

- **Text:** text, font (`sans`, `tech`, `mech`), size, bold, colour, alignment, vertical alignment, wrap, fit,
  line spacing.
- **Rectangle / ellipse:** fill, stroke, stroke width, and the 45° cut for rectangles.
- **Line:** both ends, colour, width.
- **Picture:** fit, dither, threshold, red, yellow, invert, brightness, contrast.

The colours are black, white, red and yellow (and `none` for a fill or a stroke). A colour the tag lacks is shown and
sent as its other colour, else black: on tag A or tag B yellow becomes red; on a black-white-yellow tag red becomes
yellow; on a black-and-white tag both are black. The design keeps the colour you chose.
- **Bar:** value, max, fill, frame, frame width.
- **All:** position, size, ID and SHOW IF.

**Other panels:**

- **A** (ADD) adds an element: **T** text, **R** rectangle, **E** ellipse, **L** line, **B** bar, **I** picture. A
  new text opens text entry at once.
- **L** (LIST) shows the elements in drawing order, the last drawn at the top. **Z** / **C** move the selected one
  back or forward.
- **V** (VALUES) lists the design's placeholders: `{percent}` in a text or in a bar's value is a placeholder. You can
  give each a test value. Another program fills in its own values when it sends the design (`docs/library.md`).

**Files:**

- **O** opens a design, **N** starts a new one.
- **W** saves under a name, in `~/et01/designs/`.
- **I** puts a picture into the design.
- **K** fits a design of another size to the tag. When the sizes differ, the status row says so in red-orange;
  sends scale the design anyway, and K lets you adjust the result first.

### Painting

![PAINT screen](../img/et01-paint.png)

**P** opens PAINT. A cursor paints into the paint layer, an element called `paint` that covers the whole design;
shapes, texts and pictures stay as they are.

- The arrows move the cursor. **Space** puts the pen down or lifts it; **Enter** paints one dot.
- Inks: **1** black, **2** white, **3** red, **4** yellow; **0** or **E** is the eraser.
- **B** cycles the brush size: 1, 2, 3, 5, 8.
- **L** starts a straight line and **L** again draws it.
- **K** fills the area under the cursor.
- **G** changes the step.
- **Backspace** clears the layer, after asking.
- **ESC** goes back to DESIGN with the paint layer selected.

The loupe in the corner shows the pixels around the cursor.

### Files and pictures

![FILES screen](../img/et01-files.png)

FILES has three tabs; **Z** / **C** or **Tab** switch between them:

- **DESIGNS**: `~/et01/designs/*.eptag`. Enter opens one.
- **IMAGES**: `~/et01/images/*.png`, `.jpg`, `.bmp` and `.gif`. Enter makes a new design with the picture, or puts
  it into the open design when FILES was opened with **I**.
- **TEMPLATES**: blank, message, badge, price, shelf and status. Enter makes a new design fitted to the tag.

Backspace deletes the selected file (after asking) and R reads the folders again. To bring files over, copy them
from the PC:

```bash
ssh <user>@<cardputerzero> mkdir -p et01/images et01/designs
scp photo.jpg <user>@<cardputerzero>:et01/images/
scp status.eptag <user>@<cardputerzero>:et01/designs/
```

A picture is stored in the design as a PNG of at most 1024 px a side, so Tag Studio, this app and the libraries
draw it the same.

## 7. Sending, the test pattern, tag setup

![SEND screen](../img/et01-send.png)

**S** (on TAGS or DESIGN) opens SEND with the picture as it will go to the tag; **Enter** sends it. The steps light
up in turn, from SCAN through CONNECT, UPLOAD and CLOSE to DONE, while the parts go out: 40 parts for tag A, 34 for
tag B, and a few blocks of at most 1211 bytes for a Poshiji tag (3 for the test pattern on the PSJ-213). **A
PickSmart tag refreshes after the link closes**, and its screen flickers black, white and red for 15 to 30 s; a
Poshiji tag refreshes once the upload has ended.
An upload cannot be cut half-way; ESC only says so. When it is done, Enter or ESC goes back, and S sends again.

![TAG SETUP screen](../img/et01-setup.png)

**TAG SETUP** (T on TAGS) sets how the picture is laid out for the selected tag:

| Row | Meaning |
| --- | --- |
| DESCRIPTION | A note for you |
| TYPE | The tag's type: `0033` 2.9" BWR, `410B` 2.1" BWR, then the other known PickSmart codes and the Poshiji models (`PSJ-213` 2.13" BWRY, ...). Enter types one in |
| MIRROR | `auto` (the type's own), on or off |
| SHIFT ROWS | Rows down (negative: up) |
| INVERT 180 | Turns the picture upside down |
| SCAN CANVAS | Overrides the type's scan canvas, for example `128x296` |
| ADDRESS TYPE | `public` (what both tags report) or `random`; used only when the tag is not found by a scan first |

Z / C change a row; Enter edits the text rows or toggles the others. ESC saves the changes to `tags.conf`. **T**
saves and sends the **test pattern**. On the tag, check three things:

- the word **TOP** is at the top left;
- the arrow points up;
- the red block is at the bottom right (on a tag with yellow, a yellow block is to its left).

If not:

- TOP mirrored: change MIRROR.
- Upside down: turn INVERT on.
- Scrambled, striped or slanted: the type or the scan canvas is wrong.
- One side of the frame missing: those rows are off the screen. Count the ruler ticks (one every 8 px, a long one
  every 32) and set SHIFT ROWS.

## 8. When something goes wrong

| What you see | What to do |
| --- | --- |
| *permission denied for Bluetooth* | The capabilities are missing: `sudo setcap cap_net_admin,cap_net_raw+ep /usr/share/APPLaunch/bin/et01` (install `libcap2-bin` first if `setcap` is not found). |
| *Bluetooth is blocked by rfkill* | `sudo rfkill unblock bluetooth` (`rfkill` is in `/usr/sbin`, so it needs `sudo`). It was blocked on the first CardputerZero the app ran on; once cleared, it stays cleared. A hardware block must be released on the device itself. |
| *NEMR... was not seen in 8 s* | Bring the tag closer and check its name with R on TAGS. A tag may stay quiet for a while after a refresh: take its battery out and in, and it then advertises as PICKSMART. |
| *the controller is busy with another connection* | Another program is connected to the tag (a phone app, a browser uploader, another `eptag`). Close it and try again. |
| MTU error | The link gave fewer than 247 bytes per message, and the upload needs that many. Whether the CardputerZero's radio reaches 247 is still an open check (`docs/design.md` §12). |
| The type is unknown | Set TYPE in TAG SETUP. |
| Picture turned, mirrored or cut | Send the test pattern and follow §7. |
| Red shows as black | The tag's type has no red. |
| Yellow shows as red | The tag has no yellow: tag A and tag B are black, white and red. |
| *the tag has no XTE service* | The type says Poshiji but the tag is not one: check TYPE in TAG SETUP. |

Over SSH, `/usr/share/APPLaunch/bin/et01 --info` lists the screen, keyboards, battery and file paths the app finds,
and `--keytest` prints each key as the app reads it (three ESC presses end it).

## 9. The command line on the CardputerZero

The package makes `eptag` a command:

```bash
eptag tags                                         # the known tags and where tags.conf is
eptag list                                         # scan for 8 s
eptag send --tag NEMR92943940 --test               # the test pattern
eptag send --tag NEMR92129491 --text "HELLO|!SALE 50%"
eptag send --tag NEMR92943940 --design ~/et01/designs/status.eptag --set percent=47 --set state=PRINTING
eptag render --tag NEMR92943940 --image photo.jpg --dither --preview out.png    # draw only
eptag --simulate send --tag NEMR92943940 --test --verbose                       # a simulated tag: the packets
eptag send --tag 37391610591C --test               # a Poshiji PSJ-213 (its type from tags.conf or its advertisement)
eptag --simulate send --tag 37391610591C --type PSJ-213 --test --verbose        # a simulated Poshiji tag
```

`eptag --help` lists every option. The exit code is 0 when the send was done, 1 when it failed and 2 for bad
options. Other programs on the CardputerZero can call `eptag`, or build the `eptag` library in
(`docs/library.md`). The HM-01 status card, which puts a printer's state on a tag every 5 minutes, is the example
there.

## 10. Files the app uses

| File | What |
| --- | --- |
| `~/.config/et01/tags.conf` | The tag list (shared with `eptag`) |
| `~/.config/et01/et01.conf` | The selected tag, the open design's path, and when each tag was last sent to |
| `~/.config/et01/autosave.eptag` | The open design, saved every 60 s, on exit and when the launcher ends the app |
| `~/et01/designs/` | Saved designs |
| `~/et01/images/` | Pictures to import |

With `XDG_CONFIG_HOME` set, the first three are under `$XDG_CONFIG_HOME/et01` instead.

## 11. Building it

In WSL (Ubuntu 24.04) or on Linux, with `g++`, `g++-aarch64-linux-gnu`, `dpkg-dev` and `qemu-user` (`qemu-user-static` on older Ubuntu):

```bash
bash cardputerzero/build.sh              # static arm64 et01, its self-test under qemu, eptag checks, the .deb
CXX=g++ bash cardputerzero/build.sh      # a build for the PC and its self-test
bash cardputerzero/build.sh --previews   # the PC build, then docs/img/et01-*.png and the launcher icon
```

The package is `cardputerzero/build/et01-epaper-tags_<version>_arm64.deb`. From Windows:
`wsl -d Ubuntu-24.04 -u root -- bash -lc "cd /mnt/e/GitHub/EPaperTagManager && bash cardputerzero/build.sh"`.

On the PC the app has no 320 × 170 framebuffer to draw on: `cardputerzero/build/host/et01` stops with "no
framebuffer". `--previews DIR` writes the screens as PNGs, and `--selftest` runs the checks.

## 12. All keys

| Screen | Keys |
| --- | --- |
| Everywhere | F X Z C, arrows: arrows · H ? /: keys of this screen · ESC: back |
| TAGS | ↑↓ select · Enter design · R scan · S send · P test pattern · T tag setup · O open · N new · Backspace remove from the list · ESC launcher |
| DESIGN | arrows move / resize (Shift 8 px) · M move or size · G step · Tab ] next · Shift+Tab [ previous · Enter E properties · L list · A add · V values · D duplicate · Backspace delete · U Y undo / redo · P paint · I picture · O open · N new · W save as · K fit to the tag · S send · ESC tags |
| PROPERTIES | ↑↓ field · Z C change · Enter next value or edit · Tab next element · Backspace clear ID / SHOW IF · U Y · ESC |
| LIST | ↑↓ · Z C back / forward · Enter properties · D · Backspace · U Y · ESC |
| ADD | ↑↓ Enter · T R E L B I |
| VALUES | ↑↓ · Enter edit · Backspace clear · U · ESC |
| PAINT | arrows cursor · Space pen · Enter dot · 1 2 3 4 inks · 0 E eraser · B brush · L line · K fill · G step · U Y · Backspace clear · ESC |
| FILES | ↑↓ · Z C Tab tabs · Enter use · Backspace delete · R refresh · ESC |
| SEND | Enter send / back · S again · ESC back when done |
| TAG SETUP | ↑↓ row · Z C change · Enter edit · T test pattern · ESC save |
| Text entry | keys type · ← → cursor · ↑ ↓ start / end · Tab capitals · Shift+Enter new line · Enter keep · ESC cancel |

![KEYS](../img/et01-help.png)
