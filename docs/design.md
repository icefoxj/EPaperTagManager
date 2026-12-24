# ET-01 EPaperTagManager: design

The contract of the project: what each part does, the protocol, the design format, the rendering rules that the C#
and the C++ libraries both implement, the registries, the apps and what is still to be checked on hardware. Code
that disagrees with this file is a bug in one or the other; change both together.

Status: v0.2.1 (2026-12-24): a second connection attempt on Linux when the link is not set up (§10, "Bluetooth").
Before it, v0.2.0 (2026-12-23): the Poshiji PSJ-213 (the XTE protocol, §3.2) and yellow as a fourth ink; and v0.1.0
(2026-12-02). Numbers that were not measured are design values, and the text says so.

## 1. Parts

| Part | Folder | Language | What it is |
| --- | --- | --- | --- |
| .NET core library | `src/EPaperTags.Core` | C# 15, .NET 11, no Windows APIs | Profiles, quantizer, encoders, the two upload protocols (PickSmart, XTE), simulated tags, design format and renderer, fonts |
| Windows library | `src/EPaperTags.Windows` | C#, `net11.0-windows10.0.19041.0` | WinRT BLE scan and transport, tag registry (`tags.json`), `TagClient` (one call to send), image files (WIC) |
| Windows command line | `src/EPaperTags.Cli` | C# | `eptag.exe`: list, text, image, design, test (the 2026-12-02 console app, translated) |
| Windows app | `src/TagStudio` | C# WPF | **ET-01 Tag Studio**: design, edit, import, send; tags; log |
| .NET tests | `tests/EPaperTags.Tests` | xUnit | Golden vectors, protocol, renderer, design format, registry |
| C++ library | `lib/eptag` | C++14 core + Linux BLE | `eptag`: the same core as `EPaperTags.Core`, a Linux BLE transport and the `eptag` command line |
| CardputerZero app | `cardputerzero/` | C++ (Linux, static arm64) | **E-Paper Tags** in the launcher menu: tags, designs, images, paint, send |
| Shared data | `fonts/`, `templates/`, `testdata/` | | Embedded fonts (OFL), built-in design templates, golden vectors and render fixtures |

The two libraries are the "library for other apps" the user asked for (2026-12-02): a Windows program references
`EPaperTags.Windows`; a CardputerZero (Linux) program such as HM-01 (CrealityHiMonitor) compiles `lib/eptag` in, or
calls the `eptag` command. See `docs/library.md`.

## 2. Conventions

- Unit code **ET-01**. One version for the whole project (`Directory.Build.props`,
  `lib/eptag/include/eptag/version.h`, `CHANGELOG.md`).
- Committed material in English. The 2026-12-02 console app was in European Portuguese; its command names and
  options keep the Portuguese spellings as aliases (`listar`, `texto`, `--nome`...), and `etiquetas.json` is still read.
- Mech look (house livery): graphite `#15171A` / `#1F2328`, grey `#A7ABB1`, **yellow `#FFCC00`** accents (never
  orange, never pink), red-orange `#FF5533` for warnings as lines and labels, red for faults, the unit code knocked
  out of a yellow title band, hazard stripes as polygons, 45° cuts, the chamfered stroke font for UI captions.
- The tag colours (inks) are white, black, red and yellow; a tag shows the ones it has (§6.1). In the UIs they are
  drawn as the e-paper shows them: paper `#F4F1E8`, ink `#16181B`, red `#C8102E`, yellow `#E3B505` (darker than the
  house yellow, so the tag's yellow is not taken for the UI's). These are screen colours only; the payload has no
  colour values.
- Coordinates: the **drawing** is the image as the tag is seen, landscape, x to the right and y down, pixel (0, 0) at
  the top left. The **scan canvas** is the drawing rotated and mirrored for the panel's memory order.

## 3. Tags and the BLE protocol

Two families of tags, each with its own protocol: the Gicisky / PICKSMART tags (§3.1, the user's tags A and B) and
the Poshiji tags (§3.2, the PSJ-213, user request 2026-12-23: "O programa também deve aceitar as tags da POSHIJI,
modelo PSJ-213"). A profile's payload format decides the protocol (`Xtek` → XTE, the others → PickSmart).

### 3.1 Gicisky / PICKSMART

Confirmed on the user's two tags with the console app (2026-12-02): Gicisky / PICKSMART BLE e-paper tags, black,
white and red.

| Tag | Name | Size | Type | Drawing | Notes |
| --- | --- | --- | --- | --- | --- |
| A | `NEMR92943940` | 2.9" | `0033` | 296 × 128 | rotation 90°, no mirror, planes |
| B | `NEMR92129491` | 2.1" | `410B` | 250 × 128, 122 rows visible | rotation 270° + mirror X, planes |

**The type comes from the registry (§7).** On Windows no manufacturer data was seen (nRF Connect and the console
app, 2026-12-02). The CardputerZero's LE scan does show the advertising data of both tags (`eptag list`,
2026-12-02):

| Tag | Address type | Advertised type | Battery | Firmware |
| --- | --- | --- | --- | --- |
| A | LE public | `4033` (`0033` with the 0x4000 compression bit, ignored for this model: §13.6.6) | 2.9 V | `8101` |
| B | LE public | `410B` | 2.8 V | `8101` |

`eptag list` and the apps show what is advertised; a send still takes the type from the registry (or `--type`).
Whether Windows sees the same data with Tag Studio's scan is not checked.

A tag named `NEMRxxyyzzkk` has the address `FF:FF:xx:yy:zz:kk` (gicisky-tag README). Its two top bits are `11`, the
pattern of a static random address, but both tags report an **LE public** address in the kernel's Device Found
events. A send uses the address type its scan saw. Without a scan, the registry's `address_type` applies: `public`
by default, with the other type tried if the connection gets no answer.

Protocol (service `FEF0`; `FDF0` and `FCF0` are accepted too; characteristic +1 = commands with notifications,
+2 = image):

1. Enable notifications on the command characteristic, wait 200 ms.
2. `01` → `01 F4 00` (244-byte messages: parts of 240 bytes). Up to 3 attempts, 400 ms each.
3. `02` + size (uint32 LE) + `00 00 00` → `02 00`.
4. `03` → `05 00` + part index (uint32 LE). Each part goes to the image characteristic as index (uint32 LE) + up to
   240 bytes. The tag asks for the next part, or for the same part again (resend, after 50 ms × (n − 1)); the 6th
   request in a row for the same part is a failure.
5. `05 08` = done; any other `05 xx` = error.
6. **The tag refreshes its screen only when the BLE link closes** (seen on tag A). A BWR refresh takes 15–30 s.
   Windows closes the link only when no program holds objects for the device: `TagClient` releases everything,
   then checks at 4, 6 and 8 s. Linux closes the L2CAP socket and, if the link is still up after 3 s, asks the kernel
   to disconnect (mgmt `Disconnect`).

Writes use write-with-response when the characteristic allows it, else write-without-response. An ATT MTU of at
least 247 is needed (244-byte writes); with less the upload stops with an error. The twelve divergences between the
four reference implementations (atc1441, gicisky-tag, hass-ble-esl, OpenEPaperLink) and what was chosen are in
§13.

Payload: the drawing is reduced to the tag's inks (§6.6), rotated and mirrored to the scan canvas, and packed row
by row, most significant bit first: a white plane (1 = white) followed by a red plane (1 = red; on a
black-white-yellow type it holds the yellow pixels). The `Lines` format (4-byte size header and
`75 n+7 n 00 00 00 00` per line) exists for compressed types; neither tag uses it. Four-colour PickSmart types use
another format, which is not supported (a send says so).

### 3.2 Poshiji (XTE)

The Poshiji tags speak hass-ble-esl's "XTE" protocol (`eigger/hass-ble-esl`, MIT, commit `6a4db85`,
`custom_components/ble_esl/esl_ble/xte/`). The C# and C++ code was written from its description and is checked
against its own output (`testdata/vectors/hass-xte-*`, made by `tools/vectors/gen-references.py xte`). The user has
two PSJ-213, black, white, red and **yellow** (2026-12-23: "Essa tag nova tem 4 cores"):

| Name | Address | Model | Device number | Firmware | Drawing |
| --- | --- | --- | --- | --- | --- |
| `37391910AD37` | `37:AD:10:19:39:37` | PSJ-213 (2.13") | 140 | 4.0.2 | 250 × 122, rotation 90° |
| `37391610591C` | `1C:59:10:16:39:37` | PSJ-213 (2.13") | 140 | 4.0.2 | 250 × 122, rotation 90° |

- **Name and address.** The name is the address's six bytes in reverse order, in hexadecimal
  (`37391610591C` ↔ `1C:59:10:16:39:37`). A twelve-digit name is looked up in the tag list before it is read as an
  address.
- **Advertising.** Manufacturer data with company ID `0x5258`: [0] record type (`FD`, `FE`, `FC` or `04`),
  [1] hardware revision, [2] firmware major.minor in BCD, [3] patch, [4–5] device number (uint16 BE), [6] battery %
  (at most 100), [7] chip type (high nibble) and tx power (low nibble); at least 8 bytes. The tags send a 2-byte
  `FF 01` in turn with it, which is ignored. Windows sees this data (unlike the PickSmart tags'), so the type of a
  Poshiji tag comes from its advertisement when the tag list has none.
- **Catalogue** (device number → model; hass-ble-esl `xte/devices.py`): PSJ-213 140 (250 × 122, rotation 90°),
  PSJ-266 156 (296 × 152, 270°), PSJ-290 154 (296 × 128, 270°), PSJ-420 153 (400 × 300, 0°), PSJ-750 176
  (800 × 480, 0°), all BWRY. Device numbers 97, 102, 106, 109, 119 and 122 pack their pixels another way and are
  refused. A profile's name is like `PSJ-213 2.13" BWRY 250×122`.
- **GATT.** Service `00002760-08c2-11e1-9073-0e8ac72e1001`; write `…0e8ac72e0001` (write without response);
  notify `…0e8ac72e0002`.
- **Pixels.** The scan canvas (the drawing turned by the rotation) at 2 bits a pixel, four to a byte, the first in the
  high bits: `00` black, `01` white, `10` yellow, `11` red; each row padded to four pixels with black. The PSJ-213's
  buffer is 122 × 250, 7750 bytes.
- **Run-length coding.** (count, value) byte pairs, at most 255 a run. The two halves of the pixel buffer are coded
  one after the other, separately.
- **XTEK object.** `XTEK`, the sum of bytes 12 onwards (uint32 BE), the total length (uint32 BE), the header
  `01 00000011 00000000 00000000`, then width and height (uint32 BE each), `01` (run-length coding), the coded
  length (uint32 BE) and the coded data, which starts at offset 38.
- **Frames.** A command is `XTE\x01` + length (6 + payload) + checksum + payload; a block is `XTE\x02` + length
  (uint16 BE, 7 + payload) + checksum + count + index + at most 1211 bytes of the object. The tag answers in
  `XTE\x04` frames, padded with zeros after their length byte (seen on the PSJ-213, 2026-12-23).
- **Sequence.** Enable notifications and wait 500 ms; start `01` + object length (uint32 BE) → reply body
  `01 FF BD`; every block, written in pieces of at most min(244, MTU − 3) bytes (at least 20); end `04 00` → reply
  body `04 FF`. Each reply has 5 s. Other notifications are ignored; a malformed reply or another body is an error,
  with the tag's bytes in the message.
- **Slow mode.** After a failed upload to a tag, the next one to it writes 182-byte pieces 30 ms apart
  (hass-ble-esl does the same after a lost block). A success clears it.
- **Refresh.** The tag refreshes after the end reply. hass-ble-esl writes nothing about closing the link; both apps
  close it as for the PickSmart tags.

## 4. Library layers (both languages)

```
design (.eptag JSON) ─┐
code drawing (Canvas) ─┼─► render ─► Bitmap (ink per pixel, drawing size) ─► scan canvas ─► payload ─► upload
image file ───────────┘   §6           §6.1                                   §3            §3        Transport
```

- `Bitmap`: width × height ink values (0 white, 1 black, 2 red, 3 yellow).
- `Profile`: drawing width/height, rotation (CCW), mirror X/Y, colours, format, visible height. From a PickSmart
  type code through the hass-ble-esl catalogue, else atc1441's `decodeTypes`; from a Poshiji device number or model
  name through the XTE catalogue (§3.2); then the registry's overrides.
- `Transport`: write command, write image, read notification with a timeout, discard pending notifications, maximum
  write size. Implementations: WinRT (Windows), Linux L2CAP/ATT, simulated tag (tests, `--simulate`).
- Upload: the §3.1 or §3.2 sequence over a `Transport`, with progress (part or block, count, resend).
- Client: registry lookup → scan (Windows needs a recent sighting to connect; Linux uses it for the address type)
  → connect → upload → close and confirm.

## 5. The design format (`.eptag`)

UTF-8 JSON. The Windows app, the CardputerZero app and both libraries read and write it, so a design made in Tag
Studio can be edited on the CardputerZero and filled in by another program.

```json
{
  "format": "eptag-design",
  "version": 1,
  "width": 296,
  "height": 128,
  "background": "white",
  "tag": "NEMR92943940",
  "name": "Print status",
  "elements": [
    { "type": "rect", "x": 0, "y": 0, "w": 296, "h": 26, "fill": "red", "stroke": "none" },
    { "type": "text", "x": 6, "y": 2, "w": 284, "h": 22, "text": "{state}", "font": "sans", "bold": true,
      "size": 20, "color": "white", "valign": "middle" },
    { "type": "text", "x": 6, "y": 30, "w": 140, "h": 92, "text": "{percent}%", "font": "tech", "bold": true,
      "size": 64, "fit": true, "valign": "middle" }
  ]
}
```

Top level: `format` (must be `eptag-design`), `version` (1), `width`, `height` (drawing size, 1–1024),
`background` (`white` | `black` | `red` | `yellow`, default `white`), optional `tag` (the tag it was made for), `name`,
`values` (an object of strings: sample values for the placeholders, used when the caller gives none for a key),
`elements` (drawn in order). Unknown fields are ignored; an element of an unknown type is skipped with a warning.
Reading rules shared by both libraries: whole-number fields take a JSON number rounded half up (`floor(v + 0.5)`);
a field of the wrong JSON kind keeps its default; colour, font and alignment names are matched exactly (lower
case); `values` keeps only string members; a bar's `value` may also be a JSON number (read as its text);
`brightness` and `contrast` are clamped to −100…100; a bitmap's `data` shorter than its size is padded with
transparent pixels, and its `yellow` with zeros.

Every element: `type`; optional `id` (a label for the editor and the libraries), `showIf` (the element is drawn
only when that value is set, non-empty and not `0`, `false`, `no` or `off`), `locked` (editor only). Geometry is
in whole pixels (integers). Colours are `white`, `black`, `red`, `yellow` or `none`.

| Type | Fields (default) |
| --- | --- |
| `rect` | `x`, `y`, `w`, `h`; `fill` (`none`); `stroke` (`black`); `strokeWidth` (1); `cut` (0: 45° corner cut in px) |
| `ellipse` | `x`, `y`, `w`, `h` (the bounding box); `fill` (`none`); `stroke` (`black`); `strokeWidth` (1) |
| `line` | `x1`, `y1`, `x2`, `y2` (pixel indices of the end pixels); `stroke` (`black`); `strokeWidth` (1) |
| `text` | `x`, `y`, `w`, `h` (the layout box); `text`; `font` (`sans` \| `tech` \| `mech`, `sans`); `bold` (false); `size` (16: em size in px); `color` (`black`); `align` (`left` \| `center` \| `right`, `left`); `valign` (`top` \| `middle` \| `bottom`, `top`); `wrap` (false); `fit` (false); `lineSpacing` (1.0) |
| `image` | `x`, `y`, `w`, `h` (the box); `src` (base64 of the picture file; PNG, see below); `fit` (`contain` \| `cover` \| `stretch`, `contain`); `dither` (true); `threshold` (128); `red` (true); `yellow` (true); `invert` (false); `brightness` (0, −100…100); `contrast` (0, −100…100) |
| `bitmap` | `x`, `y`, `w`, `h`; `data`: base64 of 2 bits per pixel; `yellow`: base64 of 1 bit per pixel, only when a pixel is yellow (§6.7) |
| `bar` | `x`, `y`, `w`, `h`; `value` (text, placeholders allowed, read as a number; `0`); `max` (100); `fill` (`black`); `stroke` (`black`); `strokeWidth` (1) |

**Yellow** (user decision 2026-12-23, for the PSJ-213). Designs have four inks. The format stays at version 1:
a reader without yellow (0.1.0) keeps a `yellow` colour at the field's default and draws a yellow bitmap pixel red,
the colour a BWR tag would show.

**Pictures.** Only PNG decodes to the same pixels in both languages (C# has its own PNG decoder, C++ uses stb;
JPEG, BMP and GIF go through different decoders). Programs that put a picture in a design therefore store it as
**PNG, at most 1024 px a side**. A picture that is not already such a PNG is re-encoded opaque (alpha over white)
and scaled down by area average when larger (C# `PictureFile.ToDesignPng`, C++ `toDesignPng` / `pictureForDesign`;
Tag Studio and `et01` do it on every import). A PNG within the limit is kept as it is, alpha included: drawing
composites it over white (§6.6), the same way in both languages. A reader still accepts the other formats.

**Reading rules.** A `version` above 1 is an error. Invalid base64 in `src` or `data` gives empty data (the element
draws nothing; the C++ reader also warns). Unknown element types are skipped with a warning.

**Placeholders.** In `text` and in a bar's `value`, `{key}` is replaced by the value given for `key`, else by the
design's sample value for `key`, else it stays as it is; `{{` and `}}` write `{` and `}`. Another program fills a design with values (`--set percent=47`), which
is how a status card designed in Tag Studio is updated by HM-01 (`docs/library.md`).

**Scaling to another tag.** `ScaleTo(w, h)` multiplies x and widths by w / width and y and heights by h / height
(rounding half up), font sizes and stroke widths by the smaller ratio (at least 1), and sets the new size. A
bitmap element gets the scaled box and its pixels by nearest neighbour (`source[i * w / w'][j * h / h']`, integer
division). The
templates in `templates/` are drawn for 296 × 128 and scaled this way for tag B (250 × 122 visible).

## 6. Rendering rules (identical in C# and C++)

Both renderers implement these rules with double-precision arithmetic, in the order written, so that a design
renders to the same pixels on Windows and on the CardputerZero. `testdata/render/` holds designs and their expected
images (PPM), produced by the C# renderer; the C++ tests compare against them.

### 6.1 Canvas and pixels

The canvas is `width × height` ink values, filled with `background`. Elements are drawn in order; each pixel an
element covers is set to the element's ink. Shapes are clipped to the canvas. **A pixel (i, j) is covered when its
centre (i + 0.5, j + 0.5) is inside the shape.** A colour the tag lacks is drawn in its other colour, else black:
yellow is red on a BWR tag, red is yellow on a BWY tag, both are black on a BW tag (C# `TagBitmap.Fit`, C++
`fitInk`). The canvas, the background and the send (`TagClient.Prepare`, `preparePayload`) all apply it. "Round" means
round half up, `floor(v + 0.5)`, in both languages (C#'s `Math.Round` rounds half to even: do not use it).

### 6.2 rect

With `x0 = x`, `x1 = x + w`, `y0 = y`, `y1 = y + h`, `c = cut`, a point (px, py) is inside when all hold:
`x0 ≤ px < x1`, `y0 ≤ py < y1`, `(px − x0) + (py − y0) ≥ c`, `(x1 − px) + (py − y0) ≥ c`,
`(x1 − px) + (y1 − py) ≥ c`, `(px − x0) + (y1 − py) ≥ c` (the last four only when c > 0).
The stroke of width s lies inside the box: inside the outer shape and not inside the inner shape, which uses the
box inset by s on every side and the diagonal limit `c + s·√2` measured from the outer box (`(px − x0) + (py − y0)
≥ c + s·√2`, ...). Fill first (inner shape when there is a stroke, else the whole shape), then the stroke.

### 6.3 ellipse

Centre `(x + w/2, y + h/2)`, radii `a = w/2`, `b = h/2`. Inside when `((px − cx)/a)² + ((py − cy)/b)² ≤ 1`.
The stroke is inside the outer ellipse and not inside the ellipse with radii `a − s`, `b − s` (empty when either is
≤ 0). Fill (inner ellipse when there is a stroke), then stroke.

### 6.4 line

End points at pixel centres: `A = (x1 + 0.5, y1 + 0.5)`, `B = (x2 + 0.5, y2 + 0.5)`. With `L = |B − A|`, unit
direction `d = (B − A)/L` (or (1, 0) when L = 0), normal `n = (−d.y, d.x)`, midpoint `M`, half width `h = s/2`:
inside when `−h ≤ (P − M)·n < h` and `−(L/2 + h) ≤ (P − M)·d < L/2 + h` (half-open: a 2 px line covers 2 rows).

### 6.5 text

1. Substitute the placeholders (§5).
2. Drop `\r`; split the text into paragraphs at `\n`. With `wrap`, a paragraph's words are its runs of non-space
   characters (space = U+0020 only); lines are built greedily, adding a word with one space while the line's width
   stays ≤ `w` (a word wider than `w` stays alone on its line); an empty paragraph is one empty line. Without
   `wrap` each paragraph is one line, spaces kept.
3. With size S: line pitch `P = S × 1.2 × lineSpacing`, block height `H = (n − 1) × P + 1.2 × S`.
   With `fit`, S starts at `size` and drops by 1 until every line's width ≤ w and H ≤ h, or S = 6.
4. Block top: `top` → y; `middle` → `y + (h − H)/2`; `bottom` → `y + h − H`.
   Baseline of line k (from 0): `top + 0.95 × S + k × P`. (The capitals, 0.70 em in both TTF fonts, sit centred in
   the 1.2 em line box.)
5. Line x: `left` → x; `center` → `x + (w − width)/2`; `right` → `x + w − width`.
6. Text is not clipped to its box, only to the canvas.

**TTF fonts** (`sans` = Barlow Semi Condensed, `tech` = Chakra Petch; Medium, or Bold with `bold`; `fonts/`,
SIL OFL 1.1, subset to Latin-1 and a few symbols, no hinting, no kerning):

- Glyph lookup through `cmap` (format 4, or 12 when present; platform 3 encoding 10, else 3/1, else 0/any).
  A character with no glyph uses glyph 0. Text is UTF-8 in C++ and UTF-16 in C#; both iterate code points.
- Scale `k = S / unitsPerEm`. A glyph point (fx, fy) maps to `(penX + fx·k, baseline − fy·k)`.
- Contours from `glyf`: simple glyphs (flags, repeat, x/y short and same-or-positive bits) and composite glyphs
  (components with `ARGS_ARE_XY_VALUES` offsets in words or bytes, and `WE_HAVE_A_SCALE`, `X_AND_Y_SCALE`,
  `TWO_BY_TWO` in F2Dot14; point matching is not supported).
  Between two consecutive off-curve points there is an implied on-curve midpoint. A contour that starts off-curve
  starts at the midpoint of its first and last points (or at the last point when it is on-curve). Walk: start S =
  p0 when on-curve (then visit p1…pn−1), else pn−1 when on-curve (visit p0…pn−2), else the midpoint (visit
  p0…pn−1); an on-curve point closes a pending quadratic or adds a line; an off-curve point after another closes
  the pending quadratic at their midpoint; the contour closes to S the same way.
- Each quadratic segment (P0, C, P1) is flattened into **8** lines at `t = 1/8 … 8/8`:
  `(1 − t)²·P0 + 2t(1 − t)·C + t²·P1`.
- All contours of a line are filled together with the **non-zero** rule, at pixel centres: for row j, `yc = j + 0.5`;
  an edge (x0, y0)–(x1, y1) crosses when `y0 ≤ yc < y1` (winding +1) or `y1 ≤ yc < y0` (winding −1), at
  `x = x0 + (yc − y0)·(x1 − x0)/(y1 − y0)`; crossings sorted by x (stable); pixels whose centre lies in
  `[xa, xb)` of a span with non-zero winding are covered, i.e. i from `ceil(xa − 0.5)` to `ceil(xb − 0.5) − 1`.
- The pen advances by `advanceWidth·k` from `hmtx` (no rounding, no kerning). A line's width is the sum.

**Mech font** (`mech`): the house stroke font, the glyph table of LineStudio's `MechFont.cs` plus SP-01's extra
punctuation (`, ! ' " ( ) = ? _ * [ ] & #`). Lower case is drawn as upper case.

- Cap height `c = 0.7 × S`; weight `wt = max(1, round(S × 0.09))`, bold `max(2, round(S × 0.14))`; unit
  `u = (c − wt)/6`; half weight `h = wt/2`.
- A grid point (gx, gy) maps to `(penX + gx·u + h, baseline − (gy·u + h))`. Each segment of each polyline is drawn
  as a §6.4 line with float end points (no +0.5) and width `wt`.
- Advance: `cols·u + wt + wt` per glyph; a line's width is the sum minus the last `wt` (0 for an empty line).

### 6.6 image

1. Decode the file (PNG, JPEG, BMP, GIF; first frame) to RGBA; composite over white with the alpha.
2. Brightness and contrast per channel: `v' = clamp((v − 128) × (1 + contrast/100) + 128 + brightness × 1.28, 0, 255)`
   (doubles, not rounded).
3. Target size: `contain` → `s = min(w/iw, h/ih)`; `cover` → `s = max(w/iw, h/ih)`; then `dw = max(1, round(iw·s))`,
   `dh = max(1, round(ih·s))`, placed at `x + floor((w − dw)/2)`, `y + floor((h − dh)/2)`; `stretch` → `dw = w`,
   `dh = h` at (x, y).
4. Resample to dw × dh by **area average**: destination pixel (i, j) covers the source rectangle
   `[i·iw/dw, (i + 1)·iw/dw) × [j·ih/dh, (j + 1)·ih/dh)`; each source pixel contributes its overlap area (x overlap ×
   y overlap); loop source rows outer, columns inner; the result is the weighted sum divided by the footprint area.
   Values stay doubles.
5. Quantize (the 2026-12-02 rules, from atc1441's `getPixelData`, and yellow added 2026-12-23): red when `red` is
   on, the tag has red and `R > 170 && G < 170`; yellow when `yellow` is on, the tag has yellow and
   `R > 170 && G > 170 && B < 128`; otherwise luminance `Y = 0.2126 R + 0.7152 G + 0.0722 B`, white when
   `Y > threshold`. With `dither`, Floyd–Steinberg spreads the luminance error (7/16 right, 3/16 down-left, 5/16
   down, 1/16 down-right) to neighbours that are not red or yellow; red and yellow pixels take no error. On a tag
   without yellow a yellow area goes by its luminance (pure yellow is white).
6. `invert` swaps white and black (red and yellow stay).
7. Draw the dw × dh result at its place, clipped to the element's box and to the canvas.

The same quantizer, with threshold 128 and no brightness/contrast, is `BwrQuantizer` (C#) and `quantize()` (C++),
used for plain image uploads; its yellow is off unless asked for (`allowYellow`, `QuantizeOptions::yellow`).

### 6.7 bitmap

`data` is base64 of 2 bits per pixel, row by row, rows padded to whole bytes, the first pixel in the top two bits
of each byte: 0 transparent, 1 white, 2 black, 3 red. `yellow`, written only when a pixel is yellow, is base64 of 1
bit per pixel, rows padded to whole bytes, the first pixel in the top bit: a pixel whose `data` is 3 (red) and whose
bit is set is yellow (the editors' value 4). A set bit over another value means nothing. Drawn 1:1 at (x, y),
clipped. The editors keep freehand painting in one canvas-sized bitmap element (`id` `paint`).

### 6.8 bar

The value text (after placeholders) is trimmed (spaces, tabs, CR, LF), `,` becomes `.`, and the whole text must
match `[+-]?[0-9]+(\.[0-9]+)?([eE][+-]?[0-9]+)?`; anything else, `47%`, `.5` and `5.` included, counts as 0.
`f = clamp(value / max, 0, 1)` (0 when max ≤ 0).

**Placeholder scan** (§5), left to right: `{{` → `{`; `}}` → `}`; `{` starts a key that ends at the next `}` (no
`}` left: the rest is copied as it is); the key is looked up in the caller's values, then in the design's
`values`; a key found in neither is copied with its braces. A value given as an empty string counts as given.
`showIf` looks the key up the same way, trims the value (spaces, tabs, CR, LF) and compares `false`, `no`, `off`
with case ignored. The frame is a §6.2 rect stroke (`strokeWidth`, no cut, not drawn when `stroke` is `none`).
Inside it, with `s` the stroke width (0 when `stroke` is `none`), the inner box is `x + s, y + s, w − 2s, h − 2s`;
the filled part is `x + s, y + s, round(f × (w − 2s)), h − 2s` in `fill` (nothing when that is ≤ 0).

### 6.9 Test pattern

Generated in code (C# `TestPattern.Create(profile)`, C++ `testPattern(profile)`) as a design of the drawing size
W × H with visible height V, to check rotation and mirroring on a tag:

- a 1 px rect frame `0, 0, W, H`;
- ruler ticks every 8 px as 1 px lines, 8 px long at multiples of 32 and 4 px otherwise, on the four edges
  (top: `(x, 0)–(x, len − 1)`; bottom: `(x, H − 1)–(x, H − len)`; left: `(0, y)–(len − 1, y)`; right:
  `(W − 1, y)–(W − len, y)`);
- when V < H, a dashed line on row V − 1: 4 px dashes every 8 px (`(x, V − 1)–(x + 3, V − 1)`);
- `TOP`: text `12, 8, 120, 30`, sans bold size 28;
- an arrow up the middle (`cx = W/2` rounded down): lines `(cx, 30)–(cx, V − 12)` width 4, `(cx, 12)–(cx − 12, 26)`
  and `(cx, 12)–(cx + 12, 26)` width 4;
- a block `W − 60, V − 40, 48, 28` filled red (§6.1 on a tag without red), no stroke;
- on a tag with yellow, a block `W − 112, V − 40, 48, 28` filled yellow, no stroke;
- `W×H` (for example `296×128`): text `12, V − 28, 120, 16`, sans size 14.

Ticks are added x by x (top then bottom), then y by y (left then right), from 0 in steps of 8 while < W (or < H).

**Text card** (`--text "L1|!L2"`; C# `QuickDesigns.Text`, C++ `textDesign`): a W × H design; the text is split at
`|` into n lines, a line starting with `!` is red (the `!` dropped). Row height `r = (V − 8) / n` (integer
division); the size S starts at `max(6, floor(r / 1.2))` and drops by 1 while S > 6 and any line is wider (sans
bold) than `W − 8`. Line k is a text element `4, 4 + k·r, W − 8, r`, sans bold S, centred, middle.

**Image card** (`--image`; C# `QuickDesigns.Image`, C++ `imageDesign`): a W × H design with one image element
`0, 0, W, V`, `contain`, threshold 128, red on, `dither` as asked.

**For a profile** (C# `DesignRenderer.RenderForProfile`, C++ `renderForProfile`): a design of W × V or W × H is
drawn as it is; any other size is first scaled to W × V (§5). The result is W × H, rows below the design white.

### 6.10 Arithmetic, exactly

So that both languages produce the same doubles, the expressions are evaluated as written here, left to right,
in IEEE double precision (no fused multiply-add: C++ builds use `-ffp-contract=off`).

- Pixel centre: `px = i + 0.5`, `py = j + 0.5`. Midpoints: `(a + b) * 0.5`. `√2` = `sqrt(2.0)`.
- Ellipse: `cx = x + w / 2.0`, `a = w / 2.0`; `u = (px − cx) / a`, `v = (py − cy) / b`; inside when
  `u * u + v * v <= 1.0`.
- Line: `ex = bx − ax`, `ey = by − ay`, `L = sqrt(ex * ex + ey * ey)`, `dx = ex / L`, `dy = ey / L`, `nx = −dy`,
  `ny = dx`; `qx = px − mx`, `qy = py − my`; `along = qx * dx + qy * dy`, `across = qx * nx + qy * ny`. The pixels
  tested are those of the bounding box of the four corners `M ± d·(L/2 + h) ± n·h`, `floor` to `ceil`.
- TTF glyphs: the composite transform is applied in font units (`x' = a * x + c * y + dx`, `y' = b * x + d * y +
  dy`); then every point (on and off curve) is mapped to pixels (`penX + fx * k`, `baseline − fy * k`, with
  `k = S / unitsPerEm`); implied midpoints and the flattening are computed on the mapped points:
  `t = n / 8.0`, `mt = 1 − t`, `x = mt * mt * x0 + 2 * t * mt * cx + t * t * x1` (same for y).
  The pen starts at the line's x and does `penX += advance * k` after each glyph; the line width is the sum of
  `advance * k` in order. Horizontal edges are dropped.
- Text block: `P = S * 1.2 * lineSpacing`, `H = (n − 1) * P + 1.2 * S`, middle `top = y + (h − H) / 2`,
  baseline `top + 0.95 * S + k * P`, centred line `x + (w − width) / 2`.
- Mech font: `c = 0.7 * S`, `wt = max(1, floor(S * 0.09 + 0.5))` (bold `max(2, floor(S * 0.14 + 0.5))`),
  `u = (c − wt) / 6`, `h = wt / 2.0`; a point is `(penX + gx * u + h, baseline − (gy * u + h))`; the advance is
  `cols * u + wt + wt`.
- Image: alpha `v = (c * alpha + 255 * (255 − alpha)) / 255.0`; then `v = (v − 128) * (1 + contrast / 100.0) + 128
  + brightness * 1.28`, clamped to 0…255; footprint `sx0 = (double)(i * iw) / dw`, `sx1 = (double)((i + 1) * iw) /
  dw` (same for y); overlaps `ox = min(sx1, sx + 1) − max(sx0, sx)` for `sx` from `floor(sx0)` to `ceil(sx1) − 1`
  (rows outer); sums `r += ox * oy * R` … divided by `(sx1 − sx0) * (sy1 − sy0)`; luminance
  `0.2126 * R + 0.7152 * G + 0.0722 * B`; Floyd–Steinberg `error * 7 / 16`, `error * 3 / 16`, `error * 5 / 16`,
  `error * 1 / 16`.
- ScaleTo: `x' = floor(x * sx + 0.5)` with `sx = newWidth / (double)width`; sizes, stroke widths (when not 0) and
  cuts use `min(sx, sy)` and stay at least 1 (a cut of 0 stays 0).
- Bar: `filled = floor(f * (w − 2s) + 0.5)`.
- 32-bit x86 builds need `-msse2 -mfpmath=sse`: the x87 unit keeps 80-bit intermediates and put 3 of the 24
  fixtures off in a MinGW build (`text-tech` by 77 px). `lib/eptag/build.sh --mingw` sets it; x86-64 and arm64
  use SSE / NEON doubles already.

The C++ tests render every fixture in `testdata/render` (written by the C# tests, `EPTAG_WRITE_FIXTURES=1`) and
compare the pixels: 29 of 29 identical on WSL g++ 13.3 (x86-64), aarch64 g++ 13.3 under qemu and MinGW g++ 6.3.
`fixtures.txt` gives each fixture's values and the tag's colours (`red=`, `yellow=`); the PPMs are pure white, black,
red and yellow. The `colors` fixtures draw one design for BWRY, BWR, BWY and BW tags.

## 7. Tag registry

Which type (and overrides) each tag has, by its advertised name. `type` is a PickSmart hex code (`0033`) or a
Poshiji model (`PSJ-213`, also `psj213`; `XTE 140` names a device number). A Poshiji tag needs no entry: its
advertisement gives the type and its name the address.

- **Windows** (`EPaperTags.Windows`): `%APPDATA%\EPaperTags\tags.json`, created on first use from the default next
  to the program:

  ```json
  {
    "tags": {
      "NEMR92943940": { "description": "Tag A, 2.9\" BWR", "type": "0033" },
      "NEMR92129491": { "description": "Tag B, 2.1\" BWR", "type": "410B" }
    }
  }
  ```

  Optional per tag: `mirror` (true/false: overrides the profile), `resolution` (`"128x296"`: the scan canvas),
  `shift` (rows, + down), `invert` (rotate 180°). The old `etiquetas.json` keys (`etiquetas`, `tipo`, `espelho`,
  `resolucao`, `descricao`) are read too.
- **Linux** (`eptag`): `$XDG_CONFIG_HOME/et01/tags.conf` (default `~/.config/et01/tags.conf`), INI:

  ```ini
  [NEMR92943940]
  type = 0033
  description = Tag A, 2.9" BWR
  ; mirror = auto | on | off      resolution = 128x296      shift = 0      invert = off
  ; address = FF:FF:92:94:39:40   address_type = public | random   (default: from the name, public)

  [37391610591C]
  type = PSJ-213
  ```

  `et01` writes the two known tags there on first start when the file does not exist. (A MinGW build of the C++
  library, used only for its tests on Windows, reads `%APPDATA%\et01\tags.conf`.)

## 8. Libraries and command lines (summary; details in `docs/library.md`)

- **.NET**: `TagRegistry.LoadDefault()`, `new TagClient(registry)`, `await client.SendAsync("NEMR92943940", bitmap
  or RgbaImage or design + values, options, progress, ct)`, `client.ScanAsync(...)`.
- **C++** (`#include "eptag/eptag.h"`): `Registry::loadDefault()`, `Canvas` (drawing API over §6), `Design`
  (`parseDesign`, `render(design, values)`), `LinuxBle`, `send(ble, tag, bitmap, options, progress)`.
- **Command lines**: `eptag.exe` on Windows (the console app), `eptag` on Linux (installed by the CardputerZero
  package; the same binary as the app):

  ```
  eptag list [--seconds N]
  eptag send --tag NAME (--design FILE [--set KEY=VALUE]... | --image FILE [--dither] | --text "L1|!L2" | --test)
             [--preview OUT.png] [--no-send] [--simulate] [--verbose]
  ```

  The Linux `eptag` also has `render` (draw and encode without Bluetooth), `tags` (the registry), `help` and
  `version`, the options `--type 0033 | PSJ-213`, `--registry FILE` and `--seconds` on `send`; options may come before or after the
  command, and a design's `tag` field stands in for `--tag`. Exit codes 0 (done), 1 (failed), 2 (bad options).

## 9. Windows app: ET-01 Tag Studio

WPF, .NET 11, house mech theme copied from LineStudio (LF-01). Window 1440 × 900 (minimum 1200 × 760).

- **Title band**: `ET-01` knocked out of the yellow chamfer, `// TAG STUDIO`, speed dashes, hazard bar, the BLE lamp
  and state, caption buttons.
- **Command bar**: NEW (from a template), OPEN, SAVE, SAVE AS, IMPORT IMAGE, EXPORT PNG, UNDO, REDO; the tag
  picker and SCAN; SEND (yellow).
- **Tabs**: DESIGN (the editor), TAGS (scan results, the registry, test pattern, orientation), LOG (protocol log).
- **DESIGN**: tool strip (SELECT V, TEXT T, RECT R, ELLIPSE E, LINE L, PEN P, FILL F, ERASER X, IMAGE I) and ink
  (1 black, 2 white, 3 red, 4 yellow); the canvas shows **the rendered bitmap** (§6, what the tag will show) inside a tag
  frame at a fitted zoom, with a pixel grid from 6×, selection box and handles; the right column has PROPERTIES,
  ELEMENTS (order, show, lock, duplicate, delete) and VALUES (test values for the design's `{keys}`).
- Keys: Ctrl+N/O/S, Ctrl+Z/Y, Del, Ctrl+D, arrows move 1 px (Shift 8 px), Ctrl+Enter send, F5 scan.
- `--screenshot out.png [--tab design|tags|log] [--design file]` renders the window to a PNG and exits (docs).

## 10. CardputerZero app: E-Paper Tags (`et01`)

A Linux app in the launcher's (APPLaunch) menu, built like HM-01 and SP-01:

- a static arm64 binary with `lib/eptag` compiled in, and a `.deb` package (`et01-epaper-tags`);
- the framebuffer, 320 × 170 RGB565, and the evdev keyboard;
- the HUD drawing (`gfx`, `mechfont`) copied from SP-01.
- ESC on TAGS returns to the launcher; holding ESC ends the app, which the launcher does.
- Users' manual: `docs/manual/cardputerzero.md`. Screens: `docs/img/et01-*.png` (`build.sh --previews`).

### Screens

| Screen | What it shows |
| --- | --- |
| SPLASH | The unit code and the version; `SIMULATED TAG: NO BLUETOOTH` with `--simulate` |
| TAGS | The registry and the scan: name, size, RSSI, battery (volts for a PickSmart tag, % for a Poshiji tag), the last send; the selected tag's profile |
| DESIGN | The tag's bitmap at 1:1 in a mech frame, the selected element's box, the status row (element, position, size, mode and step) |
| PROPERTIES, LIST, ADD, VALUES | Overlays on DESIGN: the selected element's fields (or the design's own), the element order, a new element, the test values of the design's `{keys}` |
| FILES | Three tabs: DESIGNS (`~/et01/designs/*.eptag`), IMAGES (`~/et01/images/*.png\|jpg\|jpeg\|bmp\|gif`), TEMPLATES (blank and the five built in), with a preview |
| PAINT | A cursor painting into the `paint` bitmap element, with a loupe |
| SEND | The rendered bitmap, the steps (SCAN, CONNECT, UPLOAD, CLOSE, DONE), the parts, the result |
| TAG SETUP | Description, type, mirror, shift, invert, scan canvas and address type of the selected tag |
| HELP | The keys of the screen it was opened from |

Everything is drawn again when something changes, at most every 30 ms, plus a 2 Hz blink (design values).

### Keys

There are two key modes:

- **Navigation.** F / X / Z / C, the arrow keys and Fn + `;` `.` `,` `/` are arrows, as on the launcher's own
  screens. Letters are commands, case ignored. H, `?` or `/` opens HELP; any key closes it. ESC goes back. In a
  confirm box Enter is yes and ESC is no. When a key is held, only the arrows repeat.
- **Text entry.** Every printable key types; f, x, z and c are letters here. ← → move the caret, ↑ goes to the start
  and ↓ to the end. Tab toggles capitals, Shift+Enter adds a new line (Text only), Enter accepts, ESC cancels.
  Number fields take only `0-9 - . ,`. Held keys repeat, except Enter, ESC and Tab.

| Screen | Keys |
| --- | --- |
| TAGS | ↑↓ select · Enter DESIGN · R scan (10 s) · S send the design · P send the test pattern · T TAG SETUP · O open · N new (templates) · Backspace remove the tag from `tags.conf` (asks) · ESC back to the launcher |
| DESIGN | arrows move or resize by the step (Shift: 8 px) · M move / size · G step 1 / 8 px · Tab or `]` next element, Shift+Tab or `[` previous (the design itself is in the cycle) · Enter or E PROPERTIES · L LIST · A ADD · V VALUES · D duplicate · Backspace delete · U / Y undo / redo · P PAINT · I import a picture · O open · N new · W save as · K fit to the tag · S send · ESC back to TAGS |
| PROPERTIES | ↑↓ field · Z / C change the value · Enter: a choice field takes the next value, the others open text entry (Text is multiline) · Tab next element · Backspace clears Id or ShowIf · U / Y · ESC |
| LIST | ↑↓ (row 0 is the design) · Z / C move the element back / front · Enter PROPERTIES · D · Backspace · U / Y · ESC |
| ADD | ↑↓ and Enter, or T text, R rectangle, E ellipse, L line, B bar, I picture |
| VALUES | ↑↓ · Enter edit · Backspace clear · U · ESC |
| PAINT | arrows move the cursor · Space pen down / up · Enter one dot · 1 black, 2 white, 3 red, 4 yellow, 0 or E eraser · B brush 1, 2, 3, 5, 8 · L line (L, move, L) · K flood fill · G step · U / Y · Backspace clear the layer (asks) · ESC back to DESIGN with the paint layer selected |
| FILES | ↑↓ · Z / C or Tab switch tab · Enter: a design opens; a picture makes a new design, or goes into the current design when FILES was opened with I; a template makes a new design fitted to the tag · Backspace delete the file (asks) · R refresh · ESC |
| SEND | Ready: Enter sends · running: ESC only shows a note (an upload is not cut) · done or failed: Enter or ESC back, S send again |
| TAG SETUP | ↑↓ row · Z / C change (the type cycles 0033, 410B, the catalogue's types, then the Poshiji models) · Enter edits description, type (`0033` or `PSJ-213`), shift or scan canvas, toggles the rest · T save and send the test pattern · ESC save to `tags.conf` and back. A tag only the scan knows starts with the type it advertises, and ESC adds it to `tags.conf` |

### Behaviour

- **Elements.** A new element goes under the paint layer; a new text opens text entry at once. Undo keeps 30 steps,
  and repeated moves of one element make one step.
- **Fitting.** Templates are fitted to the tag when a design is made from them. An opened design of another size is
  left as it is: the status row says `WxH, TAG WxH: K FITS` in red-orange, and sends scale it (§5).
- **Pictures.** Imports go through `pictureForDesign` (§5): a 1500 × 700 picture becomes an opaque 1024 × 478 PNG.
- **Text on the screen.** What the user typed (texts, file names, values, errors) is drawn in the designs' Sans face,
  rasterised at 4× and reduced to anti-aliased grey levels, with a cache. The library's renderer is 1-bit, and at
  10 px it dropped stems such as the i's. HUD captions use the stroke font.
- **Session.** The open design is kept in `~/.config/et01/autosave.eptag`, and `~/.config/et01/et01.conf` has the
  keys `tag`, `path`, `modified` and `sent.NAME = YYYY-MM-DD HH:MM`. Both are saved every 60 s, on exit and on
  SIGTERM. Sends to the simulated tag are kept in memory only and shown as `SIM`.
- **Files.** The registry is `~/.config/et01/tags.conf` (the same as `eptag::Registry::defaultPath()`; with
  `XDG_CONFIG_HOME` set, `$XDG_CONFIG_HOME/et01`). Designs and pictures are under `~/et01/`.

### Bluetooth

Bluetooth goes through the kernel, with no libraries, so the binary stays static:

- **Discovery** uses the mgmt API: `HCI_CHANNEL_CONTROL`, Start Discovery for LE, and Device Found events with the
  advertising data.
- **Connection** is an L2CAP socket on the ATT channel (CID 4). When the controller heard the tag but did not set
  the link up, the same address is tried once more after 300 ms. The kernel reports such HCI statuses as
  `ENOSYS` when it has no errno for them (0x3E "connection failed to be established"); `ECONNABORTED`,
  `ECONNRESET` and `EIO` count too. The first send from the CardputerZero failed so ("Function not implemented",
  2026-12-24), and the next attempt went through.
- **GATT is done in the app:**
  - Exchange MTU 247;
  - Read By Group Type over the primary services, taking FEF0, else FDF0, else FCF0, in 16- or 128-bit form, or
    for a Poshiji tag its 128-bit service (§3.2);
  - Read By Type for the characteristics and Find Information for the CCCD;
  - writes and notifications.
- **Radio work runs on a worker thread** (`radio.cpp`): `LinuxBle`, or `SimBle` with `--simulate`. The UI keeps
  drawing during a scan or an upload.
- **Capabilities.** The binary needs `CAP_NET_ADMIN` and `CAP_NET_RAW`. The package depends on `libcap2-bin`. Its
  `postinst` runs `setcap cap_net_admin,cap_net_raw+ep` on the binary when `setcap` exists, and prints the command
  otherwise.

### The binary's modes

`et01 [--simulate] [--fb DEVICE] [--rotate 0|90|270]` runs the app. The other modes:

- `--selftest`: 200 checks (keys, text entry, editing, files, paint, templates, import, a simulated send, tag setup,
  the session, every screen);
- `--previews DIR [--icon PNG]`: the screens and the launcher icon;
- `--info`: screen, keyboards, battery and paths;
- `--keytest`: prints keys as the app reads them; ESC three times ends;
- `--version`, `--help`.

`/usr/bin/eptag` is a link to `/usr/share/APPLaunch/bin/et01`. Called as `eptag`, or with a command word first
(`list`, `send`, `render`, `tags`, `help`, `version`), it runs `eptag::cliMain` (§8) instead of the app.

## 11. Parameters

| Parameter | Value | Where | Origin |
| --- | --- | --- | --- |
| Notify settle | 200 ms | upload | hass-ble-esl |
| Start probe | 3 × 400 ms | upload | hass-ble-esl |
| Reply timeout | 10 s | upload | design value |
| Same-part limit | 6 | upload | design value (hass-ble-esl uses a similar limit) |
| Resend back-off | 50 ms × (n − 1) | upload | hass-ble-esl |
| Expected part size | 240 B (warn otherwise) | upload | all sources |
| Minimum ATT MTU | 247 | transports | 244-byte messages + 3 |
| Windows scan before connect | 8 s, stops on sight | `TagClient` | measured need: Windows connects only to recently seen devices |
| Windows close checks | 4, 6, 8 s | `TagClient` | 2026-12-02 console app (frequent reads kept the link open) |
| Linux scan | 10 s (mgmt LE discovery) | `LinuxBle` | kernel default LE discovery window |
| Linux connect timeout | 10 s | `LinuxBle` | design value |
| Linux disconnect wait | 3 s, then mgmt Disconnect | `LinuxBle` | design value |
| XTE notify settle | 500 ms | XTE upload | hass-ble-esl |
| XTE reply timeout | 5 s (start, end) | XTE upload | hass-ble-esl |
| XTE block | at most 1211 bytes of the object | XTE upload | hass-ble-esl |
| XTE write piece | min(244, MTU − 3), at least 20 | XTE upload | hass-ble-esl |
| XTE slow mode | 182-byte pieces, 30 ms apart, after a failed upload | XTE upload | hass-ble-esl |
| Text fit minimum | 6 px | renderer | design value |
| Flattening | 8 segments per quadratic | renderer | design value |

## 12. Check on hardware

- [x] Tag Studio sends to tag A and tag B (the WinRT transport moved from the console app unchanged in logic). The
  user sent to both tags with Tag Studio 0.1.0 and reported "Tudo funcionando" ("everything works", 2026-12-02).
  The tags refreshed after Tag Studio closed the link, so the Windows close checks (4, 6, 8 s) work; which of them
  saw the link close was not recorded.

The Poshiji PSJ-213 from Windows (2026-12-23, `eptag.exe` built from the working tree):

- [x] `eptag list --seconds 10` finds both PSJ-213 with their advertisement: type PSJ-213 (device 140), battery
  100 %, firmware 4.0.2, RSSI −54 and −74 dBm.
- [x] `eptag test --tag 37391910AD37 --verbose`: the XTE service, write without response and notify found, MTU 517;
  an object of 3164 bytes in 3 blocks; start reply `58 54 45 04 09 BD 01 FF BD 00…`, end reply
  `58 54 45 04 08 03 04 FF 00…`; 1.1 s; Windows closed the link.
- [x] Tag Studio sends to a PSJ-213 (2026-12-23, the build with yellow, `release\TagStudio.exe`). The tag was not
  in the tag list, so its type came from its advertisement. Asked to check the test pattern (TOP at the top left,
  the arrow up, the yellow block left of the red one), the user reported "A tag funcionou corretamente" ("the tag
  worked correctly"): the orientation, the refresh and the four colours, so pixels coded `10` are yellow. Which of
  the two tags it was was not recorded.
- [ ] A send to the other PSJ-213 as well.
- [ ] Whether the slow mode is ever needed.
- [x] The CardputerZero (2026-12-23, `et01` 0.2.0 installed with `dpkg -i`; self-test 200 checks on the device):
  `eptag list` shows both PSJ-213 as `type PSJ-213  100 %  fw 4.0.2`, public addresses, −47 and −55 dBm, "not in
  tags.conf", beside tag A and tag B.
- [x] A send to a PSJ-213 from the CardputerZero (2026-12-24, `eptag send --tag 37391610591C --test --verbose`, 0.2.0):
  the type read from the advertisement; the XTE service found, MTU 247; 3546 bytes in 3 blocks of 244-byte writes,
  start reply `01 FF BD`, end reply `04 FF`; 1.1 s. The first attempt failed at the connection (`ENOSYS`, before
  the retry of §10 existed), the second went through; `btmon` showed LE Enhanced Connection Complete with status
  0x00 on that one.
- [x] The picture on the tag after that send. Asked whether it showed the test pattern correctly (TOP at the top
  left, the arrow up, the yellow block left of the red one), the user answered "Sim" ("yes").
- [x] 0.2.1 installed on the CardputerZero (2026-12-24, `dpkg -i`): self-test 200 checks there, and `eptag list`
  finds all four tags. Its second connection attempt has not been needed on a tag yet.

Checked on the user's CardputerZero (Ice01Zero, M5Stack's Debian 13 image, 2026-12-02; `et01` 0.1.0 installed
with `dpkg -i`):

- [x] The package installs, and `postinst` gives the binary `cap_net_admin,cap_net_raw=ep` (`libcap2-bin` was
  already installed). `et01 --selftest` passes there: 186 checks.
- [x] `hci0` is present. Bluetooth was **soft-blocked by rfkill** at first: `sudo rfkill unblock bluetooth`
  (`rfkill` is in `/usr/sbin`, outside a user's PATH) cleared it, and the block stays cleared.
- [x] mgmt Start Discovery works with the capabilities while `bluetoothd` is active. `eptag list` found both tags in
  an 8 s scan, with their advertising data (§3).
- [x] The tags' addresses are **LE public**, not random (Device Found events). The registry's default became
  `public`; a send uses the type its scan saw.
- [x] Without the capabilities, `send()` on the management socket returns 0, not −1: the kernel queues a Command
  Status 0x14 (Permission Denied) instead. The first build reported "write to the management socket: Success";
  now the status is read, and the message gives the `setcap` line.
- [x] The framebuffer is 320 × 170, 16 bpp, stride 640, red/green/blue at bits 11/5/0 (`et01 --info`).
- [x] The keyboard device is `tca8418c` (`/dev/input/event3`). Its keys are not checked yet (below).
- [x] The battery reads from `/sys/class/power_supply` (96 %), and the clock shows (NTP had set it).

Still to check:

- [ ] A send from the CardputerZero to tag A and tag B (`eptag send --test`, then the app's SEND).
- [x] The L2CAP ATT socket gets MTU 247 over the CM0's radio (a PSJ-213, 2026-12-24; not yet from tag A or B).
- [x] The link drops after the socket closes: `btmon` showed the kernel's own HCI Disconnect 2.0 s after the
  socket closed (6.40 s → 8.42 s), before the 3 s mgmt Disconnect was due (a PSJ-213, 2026-12-24).
- [ ] A PickSmart tag refreshes after a send from the CardputerZero (it refreshes only when the link closes).
- [ ] Glyphs at 10–12 px are readable on the tags (unhinted outlines at pixel centres). On screen, the mech font
  at 10–12 px makes R close to A ("ERROR", "CREALITY" in the status template's band): check on a tag, and widen R's
  leg in `MechGlyphs` (both languages, then rewrite the fixtures) if it reads wrong.
- [ ] mgmt Device Found events reach the app's control socket when `bluetoothd` already runs a discovery (the app
  listens anyway when Start Discovery answers "busy").
- [ ] LE discovery restarts when it stops by itself (Discovering = 0).
- [ ] `bluetoothd` attaching its own GATT client to the same LE link does not disturb the upload (requests the app
  does not serve get "request not supported").
- [ ] Write Without Response on the ATT socket needs no extra flow control at 40 parts.
- [ ] Whether `CAP_NET_RAW` is needed besides `CAP_NET_ADMIN`; whether the public → random address fallback is ever
  used.
- [ ] `et01` scans and sends from the launcher (`/usr/bin/eptag` scans: checked above).
- [ ] The keyboard (`et01 --keytest`):
  - whether it reports Shift, Caps Lock and Fn, or the kernel already turns Fn + `;` `.` `,` `/` into arrows;
  - whether the `[ ] { } ' " \ |` keys exist.
- [ ] The launcher's keys:
  - F / X / Z / C as arrows matches the launcher's own screens;
  - a short ESC press reaches the app, which uses ESC for back and cancel;
  - holding ESC still ends it.
- [ ] Speed and memory on the CM0: redraws at most every 30 ms, and designs with large pictures (there is a decode
  cache).
- [ ] The 7 px stroke captions and the 10–11 px anti-aliased Sans text are readable on the panel.
- [ ] `dpkg -i` without `libcap2-bin` stops on the dependency: then `apt install ./et01-epaper-tags_*.deb` (or
  `apt -f install`). Not seen: the user's device had `libcap2-bin`.
- [ ] The launcher shows the icon and the "E-Paper Tags" entry.

## 13. Decisions and alternatives

1. **One design format and one rendering rule set for both languages** (§5, §6), so a Windows design is what the
   CardputerZero sends and other programs can fill templates. Alternative: PNG as the only interchange (simpler, but
   no editing on the CardputerZero and no placeholders).
2. **Own TTF reader and scanline filler** in C# and C++ instead of WPF text or stb_truetype's rasterizer: identical
   pixels by construction. Fonts embedded, OFL (Barlow Semi Condensed: neutral, DIN-like; Chakra Petch: 45° cuts,
   the mech look). The house stroke font is the third face.
3. **Linux BLE through kernel sockets** (mgmt + L2CAP ATT) instead of BlueZ's D-Bus API: no libraries, the binary
   stays static like HM-01 and SP-01. Alternative: a small D-Bus client for `org.bluez` (no capabilities needed, but
   a D-Bus wire protocol to write and a dependency on `bluetoothd`).
4. **Unit code ET-01**, apps "Tag Studio" (Windows, like LineStudio) and "E-Paper Tags" (launcher). Alternatives
   considered: EP-01, TM-01.
5. **Image resampling by area average** in the libraries instead of WPF's or stb's scalers, for identical results.
6. From the 2026-12-02 console app, the twelve protocol divergences between the sources, kept as decided then:
   1. Red plane in the compressed format: atc1441 reads past the black plane and sends zeros; the real red plane is
      used here.
   2. Size in the compressed header includes its own 4 bytes (atc1441, hass-ble-esl, OpenEPaperLink; not
      gicisky-tag).
   3. Command 02 is 8 bytes (atc1441, hass-ble-esl; OpenEPaperLink 6, gicisky-tag 5).
   4. Write type: with response when allowed, else without.
   5. Mirror: the hass-ble-esl catalogue, else atc1441's `decodeTypes` (atc1441 decides by display kind,
      OpenEPaperLink by bit 0x100).
   6. Bit 0x4000 (compression) is ignored when the model is in the catalogue; the 2.9" BWR goes uncompressed, as
      seen on tag A.
   7. Resolution table: indices 0, 5 and 9 differ between atc1441 and OpenEPaperLink; atc1441 is followed.
   8. Part size = the tag's message size − 4, with a warning when it is not 240.
   9. Resend the part the tag asks for (gicisky-tag, hass-ble-esl).
   10. The first `01` may be lost: wait and try up to 3 times (hass-ble-esl).
   11. Visible rows of the 2.1": 122 of 128 (gicisky-tag).
   12. Line split in the compressed format: canvas-width lines of height/8 bytes (atc1441, hass-ble-esl).
7. **Anti-aliased Sans for typed text on the CardputerZero's screen** (§10). The library's 1-bit renderer drops thin
   stems at 10 px, so text the user typed is drawn at 4× and reduced to grey levels. HUD captions stay in the stroke
   font. The tag's bitmap is never anti-aliased: it is what the tag shows. Alternative: the stroke font everywhere
   (no lower case, and long file names would not fit).
8. **Pictures: PNG within 1024 px kept as they are** (§5), alpha included, with no opacity check, the same in both
   languages. Drawing composites alpha over white anyway. Alternative: re-encode every PNG with alpha (smaller risk of
   surprises, but the file changes on every import).
9. **The Poshiji protocol from hass-ble-esl** (§3.2, 2026-12-23), the only open description found; the vectors are
   its own bytes, so the encoder and the frames match it exactly. The protocol is chosen by the profile's format, and
   the tag list's `type` takes a model name (`PSJ-213`) beside the PickSmart codes. Alternatives: a second tag list
   for Poshiji tags (two files to keep), or the device number in `type` (`140` reads like a PickSmart code).
10. **Yellow as a fourth ink** (user decision 2026-12-23: "Essa tag nova tem 4 cores. O programa precisa ser
    ajustado"). This changes the 2026-12-02 requirement of three colours, for tags that have yellow.
    1. `Ink.Yellow` = 3 (after red); `Paint.Yellow` = 4, after `None`, so the values already in use do not move.
    2. A bitmap element keeps yellow as red in its 2-bit `data` plus a 1-bit `yellow` mask (§6.7): files without
       yellow do not change, and an older reader draws yellow red. Alternative: 4 bits per pixel in a version 2
       file, which 0.1.0 refuses.
    3. A colour the tag lacks becomes its other colour, else black (§6.1). Alternatives: yellow as black (a yellow
       highlight becomes heavy), or as white (a yellow mark disappears).
    4. Pictures take yellow by a threshold like red's (`R > 170 && G > 170 && B < 128`). Alternative: hass-ble-esl's
       nearest of the four colours, which would change how red is decided too and the 2026-12-02 fixtures.
    5. Yellow on screen is `#E3B505`, darker than the house yellow `#FFCC00`.
