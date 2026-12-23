# ET-01 manual: Tag Studio (Windows)

Tag Studio designs pictures for Bluetooth e-paper tags, Gicisky / PICKSMART (black, white and red) and Poshiji
PSJ-213 (black, white, red and yellow), edits them and sends them to a tag over Bluetooth. This page is the operator's guide. The design format and the
rules behind it are in `docs/design.md`; the libraries for other programs are in `docs/library.md`. The CardputerZero
app has its own page: `docs/manual/cardputerzero.md`.

> Status (2026-12-02): the protocol, the orientation of both tags and the refresh on link close were confirmed on
> tag A and tag B with the console app that Tag Studio's Bluetooth code comes from. Tag Studio 0.1.0 then sent to
> both tags (`docs/design.md` §12); everything else was checked with the simulated tag and the tests.
> Poshiji PSJ-213 (2026-12-23): Tag Studio sent the test pattern to a PSJ-213 that was not in the tag list (its type
> came from its advertisement), and the tag showed it correctly, in its four colours.

## 1. What you need

- Windows 10 version 2004 (build 19041) or later, with Bluetooth LE (built in or a USB dongle).
- `TagStudio.exe` from the [releases](https://github.com/icefoxj/EPaperTagManager/releases): one self-contained file,
  with nothing to install. Its first start unpacks it to `%TEMP%\.net\TagStudio` and takes a few seconds. The file is
  not signed, so Windows SmartScreen may ask before it runs ("More info", then "Run anyway").
- Or build it with the .NET 11 SDK: `dotnet publish src/TagStudio -c Release -p:PublishProfile=Release` writes it to
  `release\TagStudio.exe`.
- A tag within a few metres:
  - Gicisky / PICKSMART: its Bluetooth name starts with `NEMR` (for example `NEMR92943940`); right after a new
    battery it may advertise as `PICKSMART` for a while;
  - Poshiji: its name is twelve hexadecimal digits, its address with the bytes reversed (for example
    `37391610591C` is `1C:59:10:16:39:37`).

## 2. First start

The first start writes the tag list `%APPDATA%\EPaperTags\tags.json` with the two known tags:

| Tag | Name | Type | Screen |
| --- | --- | --- | --- |
| Tag A | `NEMR92943940` | `0033` | 2.9", 296 × 128, black/white/red |
| Tag B | `NEMR92129491` | `410B` | 2.1", 250 × 128, of which the top 122 rows are seen, black/white/red |

The type comes from this list: Windows sees no type in the PickSmart tags' advertising, so a PickSmart tag that is
not in the list must be added with its type (TAGS tab, §5) before it can be sent to. A Poshiji tag advertises its
model (the PSJ-213 is device 140), so it can be sent to straight from SCAN; add it to the list to give it a
description or settings:

| Tag | Name | Type | Screen |
| --- | --- | --- | --- |
| Poshiji | `37391910AD37`, `37391610591C` | `PSJ-213` | 2.13", 250 × 122, black/white/red/yellow |

## 3. The window

![Tag Studio, DESIGN tab](../img/tagstudio-design.png)

- **Title band:** `ET-01 // TAG STUDIO`, the Bluetooth lamp and state (`BLE IDLE`, `BLE SCAN`, `BLE SEND`, `BLE OK`
  green, `BLE FAULT` red, `BLE SIM` for the simulated tag) and the selected tag.
- **Command bar:** NEW (blank or from a template), OPEN, SAVE, SAVE AS, IMPORT IMAGE, EXPORT PNG, UNDO, REDO; at the
  right the **tag picker**, SCAN and the yellow **SEND**.
- **Tabs:** DESIGN (the editor), TAGS (scan, tag list, test pattern, send options), LOG (what happened, packets).
- **Status bar:** the last message and, during a send, the progress of the parts.

## 4. Designing

The canvas shows **exactly the pixels the tag will show**, drawn in paper colours inside a picture of the tag, at the
largest whole zoom that fits (the zoom is printed on the tag body; from 6× a pixel grid appears). A colour the tag
lacks is shown and sent as its other colour, else black: on tag A or tag B (black, white, red) yellow becomes red;
on a black-white-yellow tag red becomes yellow; on a black-and-white tag both are black. The design keeps the colour
you chose, so the same design shows yellow again on a tag that has it.

### Tools (left strip; the letter is the key)

| Tool | Key | Use |
| --- | --- | --- |
| SELECT | V | Click an element to select it; drag to move; drag a yellow handle to resize; arrows move 1 px (Shift 8 px). Double-click a text to edit it. |
| TEXT | T | Drag a box (or click for a default box), then type in TEXT under PROPERTIES. |
| RECT | R | Drag a rectangle in the ink. Shift: a square. |
| ELLIPSE | E | Drag an ellipse. Shift: a circle. |
| LINE | L | Drag a line. Shift: horizontal, vertical or 45°. |
| PEN | P | Paint pixels in the ink (PEN SIZE 1 to 8). |
| FILL | F | Fill the area of one colour under the click with the ink. |
| ERASER | X | Erase painted pixels (shapes, texts and pictures stay). |
| IMAGE | I | Drag a box (or click for the whole tag) and pick a picture. |

**Inks:** 1 black, 2 white, 3 red, 4 yellow. New shapes take the ink; PEN, FILL and the eraser paint into one
*paint layer*, an element called `paint` that covers the whole design (ERASE ALL removes it). The yellow swatch shows
the e-paper's yellow (#E3B505), darker than the app's own yellow.

### PROPERTIES

With nothing selected, PROPERTIES edits the design: name, width, height, background and the tag it was made for.
With an element selected it shows that element's fields; a field that does not parse turns red-orange and nothing
changes until it does.

- **Text:** text (Enter makes a new line), font (`sans` Barlow Semi Condensed, `tech` Chakra Petch, `mech` the house
  stroke font, capitals), bold, size in pixels, colour, horizontal and vertical alignment, WRAP (break between words)
  and FIT (shrink until it fits, down to 6 px), line spacing.
- **Rectangle / ellipse:** fill and stroke (`black`, `white`, `red`, `yellow`, or `none` for no fill or no outline),
  stroke width, and for rectangles the 45° corner cut.
- **Line:** both ends, colour, width.
- **Image:** fit (`contain` the whole picture, `cover` fill the box, `stretch`), DITHER (Floyd–Steinberg on the greys,
  best for photos), THRESHOLD (luminance above it is white, 128), RED (strong reds stay red), YELLOW (strong yellows,
  R and G above 170 and B below 128, stay yellow on a tag with yellow), INVERT (black and white swap; red and yellow
  stay), BRIGHTNESS and CONTRAST (−100 to 100).
- **Bar:** value (a number or a placeholder like `{percent}`), max, fill, frame and frame width.
- **All:** ID (a name other programs find the element by) and SHOW IF (a placeholder key: the element is drawn only
  when that value is set and is not empty, `0`, `false`, `no` or `off`).

### ELEMENTS

The list of elements, **the top of the list drawn last** (on top). UP and DOWN change the order, COPY duplicates
(Ctrl+D), LOCK keeps an element from being picked on the canvas, HIDE hides it in the editor only (it is still saved
and sent), DEL deletes (Del).

### VALUES and placeholders

Write `{key}` in a text or a bar value and the VALUES panel lists `key` with a test value, saved in the design. When
another program sends the design it gives its own values (for example `percent = 47`), which is how a status card made
here is filled in by HM-01 or a script (`docs/library.md`). `{{` and `}}` write braces.

### Templates, sizes and files

- NEW offers **blank** and five templates: message, badge, price, shelf and status. They are drawn for 296 × 128
  and scaled to the selected tag.
- A design whose size is not the tag's shows `design 296×128 → sent scaled to 250×122` and **FIT TO TAG**: sends
  scale it anyway, FIT TO TAG does it in the design so you can adjust the result.
- A 250 × 128 design on tag B shows hazard stripes over its bottom 6 rows: the tag does not show them.
- Designs are `.eptag` files (JSON). Pictures inside them are kept as PNG of at most 1024 px a side, so the
  CardputerZero app and the libraries draw them the same.
- EXPORT PNG saves the drawing as the tag will show it (white, black and red pixels only).
- UNDO / REDO: Ctrl+Z / Ctrl+Y, 200 steps; typing in a field or nudging makes one step per pause.

## 5. Tags

![Tag Studio, TAGS tab](../img/tagstudio-tags.png)

- **SCAN 10 S** (F5) lists the tags heard: name, address, signal, battery (volts for a PickSmart tag, percent for a
  Poshiji tag), type (when advertised: the Poshiji tags do), screen and whether the tag is IN LIST or NEW. USE IN THE LIST picks the tag and copies it into the editor on the right.
- **TAG LIST** edits `tags.json`: NAME (as advertised), DESCRIPTION, TYPE (`auto` = from the advertisement, which
  only the Poshiji tags send; `0033` = 2.9" BWR, `410B` = 2.1" BWR, `PSJ-213` = Poshiji 2.13" BWRY, and the other
  PickSmart codes and Poshiji models), MIRROR (`auto` = the type's own), CANVAS (overrides
  the scan canvas, as atc1441's uploader's Width × Height, for example `128x296`), SHIFT (rows down, negative up),
  INVERT (180°) and ADDRESS (only when the name does not give it). SAVE TO LIST writes the file; FOLDER opens it.
- **TEST PATTERN** shows the tag's test pattern as it will appear and SEND TEST PATTERN sends it. On the tag, **TOP**
  must be at the top left, the arrow must point up and the red block must be at the bottom right (on a tag with
  yellow, a yellow block is to its left):
  - TOP mirrored: set MIRROR to `on` (or `off` if it was on);
  - upside down: tick INVERT;
  - scrambled, striped or slanted: wrong type or canvas;
  - one side of the frame missing: those rows are off the screen, count the ruler ticks (every 8 px, long every 32)
    and set SHIFT.
- **SEND:** *send to a simulated tag* runs the whole protocol against a tag simulated in the app (no Bluetooth; the
  button reads SEND (SIM)); *log every protocol packet* writes each packet to the LOG.

## 6. Sending

Pick the tag in the bar and press **SEND** (Ctrl+Enter). Tag Studio:

1. scans for the tag (up to 8 s; Windows connects only to a tag it saw recently);
2. draws the design for the tag (scaled if needed, shifted and turned as the tag list says);
3. connects and uploads the picture, showing the progress:
   - a PickSmart tag in 240-byte parts (40 parts for tag A, 34 for tag B);
   - a Poshiji tag run-length coded, in blocks of at most 1211 bytes (3 for the test pattern on the PSJ-213);
4. closes the link and waits for Windows to drop it: **a PickSmart tag refreshes only then**, and a black/white/red
   screen flickers for 15 to 30 s. A Poshiji tag refreshes once the upload has ended.

CANCEL (or Esc) stops a scan or a send.

## 7. LOG

![Tag Studio, LOG tab](../img/tagstudio-log.png)

Every step with its time: `info`, `ok` (green), `warn` (red-orange), `error` (red) and `packet` (cyan, with *log every
protocol packet*: `→` written to the tag, `←` from the tag). COPY puts the whole log on the clipboard (long packets are
cut in the list, not in the copy).

## 8. When something goes wrong

| What you see | What to do |
| --- | --- |
| *The tag ... did not show up in 8 s* | Bring it closer; check its name in SCAN. After a refresh a tag may stay quiet for a while: take the battery out and in, it then advertises as PICKSMART. |
| *... does not advertise because Windows still has a link open to it* | Another program was connected to the tag (for example atc1441's uploader in a browser). Close it, or turn Windows' Bluetooth off and on. |
| *Sent, but Windows kept the link open* | The tag refreshes when the link closes: close other Bluetooth programs, or turn Bluetooth off and on. |
| *The tag's type is unknown* | Add the tag in TAGS › TAG LIST with its type, SAVE TO LIST. |
| MTU error | Windows negotiated less than 247 bytes; try another Bluetooth adapter. |
| Picture turned, mirrored or cut | Send the test pattern and follow §5. |
| Red shows as black | The selected tag has no red (or its type says so). |
| Yellow shows as red | The selected tag has no yellow: tag A and tag B are black, white and red. |
| *The tag has no XTE service* | The type says Poshiji but the tag is not one: check TYPE in the tag list. |

## 9. Keys

| Key | Action |
| --- | --- |
| Ctrl+N / Ctrl+O / Ctrl+S / Ctrl+Shift+S | New (template menu) / open / save / save as |
| Ctrl+Z / Ctrl+Y | Undo / redo |
| Ctrl+Enter | Send |
| F5 | Scan |
| Esc | Cancel a send or scan; leave a text field; back to SELECT; deselect |
| Del, Ctrl+D | Delete, duplicate |
| Arrows (Shift) | Move the selection 1 px (8 px) |
| V T R E L P F X I | Tools |
| 1 2 3 4 | Black, white, red, yellow ink |

In a text field the keys type; Esc leaves the field.

## 10. Command line

`TagStudio.exe [design.eptag] [--tab design|tags|log]` opens a design on a tab. `--screenshot out.png` renders the
window to a PNG and exits (how the pictures on this page were made; `--select N` selects element N first).
