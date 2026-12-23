# ET-01 libraries: sending pictures to the e-paper tags from other programs

Two libraries draw a picture for an e-paper tag and send it over Bluetooth LE: `EPaperTags.Core` +
`EPaperTags.Windows` (.NET, Windows) and `eptag` (C++14, Linux, in `lib/eptag`). Both speak to two families of tags:
Gicisky / PICKSMART (black, white and red; `docs/design.md` §3.1) and Poshiji PSJ-213 (black, white, red and yellow;
the XTE protocol, §3.2). The caller does not choose: the tag's type picks the protocol, the payload and the colours.
Both read the same design files (`.eptag`, §5) and draw them to the same pixels (§6), so a card made in Tag Studio on
Windows looks the same when a CardputerZero program fills it in and sends it.

This page covers the C++ library, its `eptag` command line, the concept it was made for (HM-01, CrealityHiMonitor
on the CardputerZero, putting the printer's status on a tag every 5 minutes) and, at the end, the .NET library.

## C++ (`lib/eptag`)

### What is in it

```
lib/eptag/
  include/eptag/    public headers; eptag.h includes them all
  src/              the portable core: designs, rendering, fonts, encoding, the upload protocol, the registry
  linux/            att.*      GATT client over any ATT link (portable)
                    att_sim.*  a simulated GATT server and SimBle: a whole tag in memory (portable)
                    mgmt.*     the kernel's Bluetooth management packets (portable)
                    ble_linux.*  LinuxBle: discovery and the ATT socket (Linux only)
  tools/            the eptag command line (eptag::cliMain) and its main.cpp
  examples/         print_status.cpp: the HM-01 status card
  test/             the tests (build.sh runs them)
  third_party/stb/  stb_image and stb_image_write (public domain / MIT): picture files
  build.sh          builds and tests (see below)
```

The core needs no libraries and no threads: plain C++14, the C library and stdio for files. Fonts are compiled in
(Barlow Semi Condensed and Chakra Petch, OFL, `src/fonts_data.inc` from `tools/embed_fonts.py`), so the binary
needs no files beside the design.

### Building it into a program

Add the sources and the include folders to the program's build:

| What | Files |
| --- | --- |
| The core (always) | `lib/eptag/src/*.cpp` |
| Bluetooth on Linux | `lib/eptag/linux/att.cpp`, `mgmt.cpp`, `ble_linux.cpp` |
| The simulated tag (tests, `--simulate`) | `lib/eptag/linux/att_sim.cpp` (needs `att.cpp`) |
| The command line inside the program | `lib/eptag/tools/cli.cpp` (call `eptag::cliMain(argc, argv)`) |
| Include folders | `lib/eptag/include`, `lib/eptag/linux` (and `lib/eptag/tools` for `cli.h`) |

Flags: `-std=c++14 -ffp-contract=off`. The second one matters: the renderer's arithmetic is written down exactly
(§6.10) and a fused multiply-add rounds differently, which moves text edges by a pixel. On 32-bit x86 also add
`-msse2 -mfpmath=sse` (x87 registers keep 80-bit intermediates; the tests found 3 of 24 render fixtures off by up to
77 pixels with MinGW until this was set). arm64 and x86-64 need nothing more. It links statically (`-static`), as
HM-01 and SP-01 do.

`-DEPTAG_NO_STB` leaves out the picture files: `decodeImage` and `writePng` then return false, image elements are
skipped (or decoded by your own `RenderOptions::decode`), and previews can still be written as PPM.

`lib/eptag/build.sh` builds and runs everything (in WSL or on Linux): the tests on the host and on arm64 under
`qemu-aarch64-static`, `eptag` for the host and for arm64 (static), `print_status`, and smoke tests of both.
`lib/eptag/build.sh --mingw` (Git Bash on Windows) builds and runs the core's tests with MinGW gcc 6.3, the oldest
compiler the family keeps code for.

### Sending a design: the short way

```cpp
#include "eptag/eptag.h"
#include "ble_linux.h"

eptag::Registry tags = eptag::Registry::loadDefault();          // ~/.config/et01/tags.conf
const eptag::TagEntry* tag = tags.find("NEMR92943940");        // its type gives size, rotation, colours

eptag::Design card;
std::string err;
if (!eptag::loadDesignFile("status.eptag", card, &err)) { /* err says why */ }

eptag::LinuxBle ble;                                           // needs CAP_NET_ADMIN + CAP_NET_RAW (below)
eptag::SendResult r = eptag::sendDesign(ble, *tag, card, {{"state", "PRINTING"}, {"percent", "47"}});
if (!r.ok) fprintf(stderr, "not sent: %s\n", r.error.c_str());
```

`sendDesign` fills the placeholders, scales the design when it was made for another size, draws it, turns it into
the tag's payload, finds the tag (scan), connects, uploads and closes the link. The tag refreshes its screen after
the link is closed. The call blocks until then; run it on a worker thread if the program has a screen to keep alive.

### The steps one by one

```cpp
eptag::Profile profile;
tag->profile(profile, nullptr, &err);                // 296 x 128, rotation 90, BWR, ... (registry overrides applied)

// 1. a drawing: from a design...
eptag::Bitmap drawing = eptag::renderForProfile(card, profile, values);

// ...or drawn in code (§6 rules; Paint::White / Black / Red / Yellow / None)
eptag::Canvas c(profile);                            // the drawing size and the tag's colours
c.rect(0, 0, 296, 24, eptag::Paint::Black);
eptag::TextStyle st;
st.face = eptag::FontFace::Mech; st.size = 18; st.color = eptag::Paint::White; st.valign = eptag::VAlign::Middle;
c.textBox(6, 0, 284, 24, "CREALITY HI", st);
c.bar(6, 100, 284, 14, 47, 100, eptag::Paint::Red);
eptag::Bitmap drawn = c.bitmap();

// ...or a picture file, a text card, the test pattern
eptag::Design pic  = eptag::imageDesign(fileBytes, profile, /*dither*/ true);
eptag::Design text = eptag::textDesign("HELLO|!SALE 50%", profile);   // one line per |, ! = red (yellow on BWY)
eptag::Design test = eptag::testPattern(profile);

// 2. a preview (optional)
eptag::writePng("preview.png", drawing);

// 3. send it
eptag::SendOptions opt;                              // scanSeconds = 8, upload timings, log
eptag::SendResult r = eptag::send(ble, *tag, drawing, opt, [](const eptag::SendProgress& p) {
    // p.phase: Preparing, Scanning, Connecting, Uploading (p.part of p.partCount), Closing, Done, Failed
});
```

### The headers

| Header | What it gives |
| --- | --- |
| `eptag/design.h` | `Design`, `Element`, `Values` (a `std::map` of key → text); `parseDesign` / `writeDesign`, `loadDesignFile` / `saveDesignFile`; `scaleTo`; `substitute`, `isShown`, `placeholderKeys`; `testPattern`, `textDesign`, `imageDesign` |
| `eptag/render.h` | `Canvas` (rect, ellipse, line, bar, text, textBox, image, blit, draw), `render(design, values, options)`, `renderForProfile(design, profile, values)`, `renderOptionsFor(profile)` |
| `eptag/image.h` | `Bitmap` (one ink per pixel: white, black, red, yellow), `RgbaImage`, `quantize`, rotations, mirrors, `padTo`, `toDesignPicture` (opaque over white, at most `kPictureMaxSide` = 1024 px a side, area average), `fitInk` and `forColors` (the colours a tag can show) |
| `eptag/imageio.h` | `decodeImage` (PNG, JPEG, BMP, GIF), `encodePng`, `writePng`, `writePpm`, `readFile`, `writeFile`; a picture for a design: `pictureForDesign` (the file as it is when `isDesignReadyPicture`, a PNG of at most 1024 px, else `toDesignPng`), `isPng` |
| `eptag/profile.h` | `Profile` (drawing size, rotation, mirror, colours, payload format, visible rows; `hasRed`, `hasYellow`, `protocol`), `profileForType`, `decodeType`; the Poshiji models: `xteCatalog`, `profileForXteDevice`; either kind: `TagType`, `parseTagType` ("0033" or "PSJ-213"), `profileForTagType` |
| `eptag/registry.h` | `Registry` (`loadDefault`, `loadFile`, `find`, `upsert`, `saveFile`), `TagEntry` (`profile`, `resolveAddress`) |
| `eptag/client.h` | `Ble` (the Bluetooth interface), `FoundTag`, `send`, `sendDesign`, `preparePayload`, `SendOptions`, `SendProgress`, `SendResult` |
| `eptag/encode.h`, `protocol.h` | the scan canvas, the payload formats, the upload over a `Transport` (§3) |
| `eptag/advert.h` | the manufacturer data (type, battery, firmware) of both kinds (`Advertisement`, `XteAdvertisement`), `NEMR...` name → address, a Poshiji name → address |
| `ble_linux.h` | `LinuxBle` (scan, connect, closeLink), `permissionHint()` |
| `att_sim.h` | `SimBle`: tags in memory that answer like the real ones, for tests and `--simulate` |
| `cli.h` | `cliMain(argc, argv)`: the `eptag` command line |

Conventions: functions that can fail return `bool` and write a sentence for people into an optional
`std::string* err`; nothing throws. `Design`, `Bitmap` and `Profile` are plain values. The core has no global
state that changes (the fonts are loaded once, safely from any thread), so two threads may draw at the same time;
a `Ble` object belongs to one thread.

Colours: `Ink` and `Paint` have white, black, red and yellow. A colour the tag lacks becomes its other colour, else
black (§6.1): red is drawn yellow on a black-white-yellow tag, yellow is drawn red on a black-white-red tag, and both
are black on a black-and-white tag. `Canvas c(profile)`, `renderForProfile` and `renderOptionsFor(profile)` take the
tag's colours; `Canvas(w, h)` has all four, and a black-and-white canvas is `Canvas(w, h, Ink::White, false, false)`.
`fitInk` and `forColors` apply the rule to a drawing, and `send` does it before encoding. Pictures keep yellow only when
the image element's `yellow` option is on and the tag has yellow (`QuantizeOptions::yellow`).

### Bluetooth on Linux

`LinuxBle` talks to the kernel directly, with no BlueZ libraries and no D-Bus, so the binary stays static
(§13.3): discovery through the management socket (Start Discovery for LE, Device Found events with the
advertising data) and the GATT link through an L2CAP socket on the ATT channel, with the GATT client in
`linux/att.cpp` (MTU 247; service FEF0 and its two characteristics for a PickSmart tag, the XTE service
`00002760-08c2-11e1-9073-0e8ac72e1001` and its two for a Poshiji tag; notifications).

`Ble::connect(address, random, protocol, log, err)` takes the protocol (`profile.protocol()`), so the GATT client
looks for the right service; `send` passes it for you. A program that implements its own `Ble` must too.

It needs root or two capabilities on the binary:

```
sudo setcap cap_net_admin,cap_net_raw+ep /path/to/program
```

(the CardputerZero package does this in its `postinst`; `eptag::permissionHint()` gives the line with the right
path). `bluetoothd` may keep running. Errors say what to do: blocked radio (rfkill), missing permission, the
controller busy, or "NEMR... was not seen in 8 s: is it near, and not connected to another program?". A tag keeps
one link at a time, so two programs must not send to the same tag at the same moment.

To list the tags nearby, call `ble.scan(seconds, onTag, found, &err)`. `onTag` sees every update of a tag-like
device and returns **true to go on, false to stop early**; `found` ends up with the tags, strongest first.

Not yet checked on the device: see `docs/design.md` §12.

### The tag registry

The library takes a tag's type from a list, not from the air. The CardputerZero's scan does see the type in the
advertising data (`eptag list` shows it; `FoundTag::advertisedType` reads it), but Windows saw none for the PickSmart
tags, so the list stays the one source. A type is a PickSmart code in hexadecimal (`0033`) or a Poshiji model
(`PSJ-213`); `TagEntry::tagType` reads either. `eptag` and the CardputerZero app read the advertisement only to fill
in a tag the list does not have yet. The list is `$XDG_CONFIG_HOME/et01/tags.conf`, by default
`~/.config/et01/tags.conf`, written with the two known tags the first time `Registry::loadDefault()` or `eptag` runs.
The CardputerZero app, `eptag` and any program using the library share it.

```ini
[NEMR92943940]
type = 0033
description = Tag A, 2.9" BWR

[NEMR92129491]
type = 410B
description = Tag B, 2.1" BWR
; optional: mirror = auto | on | off   resolution = 128x250   shift = 0 (rows, + down)   invert = off (180°)
;           address = FF:FF:92:12:94:91   address_type = public | random   (default: from the name, public)

[37391610591C]
type = PSJ-213
description = Poshiji 2.13" BWRY
```

A Poshiji tag's name is its address with the bytes reversed (`37391610591C` is `1C:59:10:16:39:37`).

## The `eptag` command line (Linux)

The same binary as the CardputerZero app (`/usr/bin/eptag` is a link to it, §10), or the standalone build from
`lib/eptag/build.sh`. Options may come before or after the command.

```
eptag list [--seconds N]
eptag send --tag NAME (--design FILE [--set KEY=VALUE]... | --image FILE [--dither]
           | --text "L1|!L2" | --test) [--preview OUT.png] [--no-send] [--simulate] [--verbose]
eptag render ...   as send, without sending (use --preview)
eptag tags         the known tags (tags.conf) and where the file is
eptag help | version
```

| Option | Meaning |
| --- | --- |
| `--tag NAME` | the advertised name (`NEMR...`, or `37391610591C` for a Poshiji tag); its type comes from `tags.conf`, else from its advertisement. A design that names its tag needs no `--tag` |
| `--type CODE` | the type when the tag is not in `tags.conf`: a PickSmart code (`0033`, `410B`, ...) or a Poshiji model (`PSJ-213`) |
| `--design FILE` | an `.eptag` design; `--set KEY=VALUE` fills its `{placeholders}` (repeat it) |
| `--image FILE` | a PNG, JPEG, BMP or GIF picture, fitted to the visible area; `--dither` for photos |
| `--text "A\|!B"` | one centred line per `\|`; `!` at the start makes the line red (yellow on a tag with yellow and no red, black on a black-and-white tag) |
| `--test` | the test pattern (shows rotation, mirror and the visible rows) |
| `--preview FILE` | saves the drawing that would be sent (`.png`, or `.ppm`) |
| `--no-send` | stops after drawing and encoding |
| `--simulate` | a simulated tag instead of Bluetooth (checks the whole path without a tag) |
| `--seconds N` | how long to scan, 1–120 (8) |
| `--registry FILE` | another `tags.conf` |
| `--verbose`, `-v` | every packet |

Exit codes: 0 sent (or drawn, with `--no-send`), 1 failed (the reason on stderr), 2 wrong options.

```
eptag list
eptag send --tag NEMR92943940 --test
eptag send --tag NEMR92129491 --image logo.png --preview /tmp/logo.png
eptag send --design status.eptag --set state=DONE --set percent=100
eptag --simulate send --tag NEMR92943940 --text "HELLO|!SALE 50%" --preview /tmp/t.png
eptag send --tag 37391610591C --test                  # a Poshiji PSJ-213: the test pattern has a yellow block
eptag --simulate send --tag 37391610591C --type PSJ-213 --test --verbose   # a simulated Poshiji tag
```

## The concept: HM-01's status card every 5 minutes

HM-01 already knows the printer's state, progress, times and file. With the library compiled in, it can keep a tag
next to the printer showing them, readable from across the room and without power between updates (e-paper keeps
its picture). This is a concept: HM-01 does not do it yet. `lib/eptag/examples/print_status.cpp` is the whole idea
in one page and runs today with `--simulate`.

**The card.** `templates/status.eptag` (296 × 128, scaled for the 2.1" tag): a black band with `{printer}` and a
red `{state}` chip, the big `{percent}%`, `{eta}`, `{left}` and `{layer}`, a progress bar on `{percent}`, the
`{file}` name, and a red panel with `{error}` that is drawn only when an error is given (`showIf`). Anyone can
change the card in Tag Studio without touching HM-01, as long as the placeholder names stay.

**The loop** in HM-01, on a worker thread:

```cpp
// once
eptag::Registry tags = eptag::Registry::loadDefault();
const eptag::TagEntry* tag = tags.find(settings.statusTag);        // e.g. "NEMR92943940"; none = feature off
eptag::Design card;
eptag::loadDesignFile(settings.statusCard, card);
eptag::Profile profile;
tag->profile(profile);
eptag::LinuxBle ble;
eptag::Bitmap lastSent;

// every 5 minutes while a print runs, and at once when the state changes (start, pause, done, error)
eptag::Values v = {{"printer", "CREALITY HI"}, {"state", "PRINTING"}, {"percent", "47"}, {"eta", "14:32"},
                   {"left", "1:25"}, {"layer", "120/300"}, {"file", "benchy.gcode"}, {"error", ""}};
eptag::Bitmap card1 = eptag::renderForProfile(card, profile, v);
if (card1 != lastSent) {                                            // nothing new: no radio, no refresh
    eptag::SendResult r = eptag::send(ble, *tag, card1);
    if (r.ok) lastSent = card1;                                     // failed: try again at the next tick
    else log("status tag: " + r.error);
}
```

Why these choices:

- **5 minutes.** A print's progress moves slowly; each update costs the tag a connection and a full screen refresh
  (several seconds of e-paper waveform), which is what drains its coin cell. Every 5 minutes, plus the state
  changes, keeps the card current to within a few percent. The interval is a design value, not a measured battery
  budget.
- **Skip when unchanged.** Comparing the rendered bitmap costs nothing and avoids refreshes during long layers.
- **Retry at the next tick, not in a loop.** A tag that is out of reach or busy must not keep the radio busy; the
  last good card stays on the screen meanwhile.
- **A worker thread.** `send` blocks for the scan, the upload and the refresh wait; HM-01's screen and printer
  polling go on.
- **One sender at a time.** If the ET-01 app is open and sending to the same tag, HM-01's attempt fails with a clear
  error and succeeds at the next tick.

**Without compiling the library in**, HM-01 (or a shell script, or a cron job) can run the command instead; it
needs the same capabilities, which the `eptag` link already has on the CardputerZero:

```
eptag send --tag NEMR92943940 --design /path/to/status.eptag \
     --set state=PRINTING --set percent=47 --set eta=14:32 --set left=1:25 --set layer=120/300
```

Try the example without a tag (from the repository root, after `lib/eptag/build.sh`):

```
lib/eptag/build/host/print_status --tag NEMR92943940 --template templates/status.eptag --simulate \
     --preview /tmp/status.png state=PRINTING percent=63 eta=15:10
```

## .NET (Windows)

Two projects, both .NET 11:

| Project | Target | What it has |
| --- | --- | --- |
| `src/EPaperTags.Core` | `net11.0`, no Windows APIs | Profiles (`ProfileCatalog`, `TagProfile`, the Poshiji models in `XteCatalog`), the image encoders (`ImageEncoder`, `XteEncoder`), the upload protocols (`ImageUploader`, `XteUploader` over `ITagTransport`), the simulated tags (`SimulatedTag`, `SimulatedXteTag`), the design format (`Design`, `DesignJson`), the renderer (`Canvas`, `DesignRenderer`), `QuickDesigns` and `Templates`, PNG (`PngCodec`), `PictureFile`, the tag registry (`TagRegistry`), the fonts |
| `src/EPaperTags.Windows` | `net11.0-windows10.0.19041.0` | Bluetooth through WinRT (`TagScanner`, `WinRtTagTransport`), picture files through WIC (`WicImageDecoder`: PNG, JPEG, BMP, GIF, TIFF) and **`TagClient`**, the one-call sender; ships the default `tags.json` |

Reference `EPaperTags.Windows` (it brings the core). The program's target must be
`net11.0-windows10.0.19041.0` or later (WinRT Bluetooth needs Windows 10 2004).

### Sending: the short way

```csharp
using EPaperTags.Core.Designs;
using EPaperTags.Core.Registry;
using EPaperTags.Windows;

var client = new TagClient(TagRegistry.LoadDefault());           // %APPDATA%\EPaperTags\tags.json
var card = DesignJson.Load("status.eptag");                      // made in Tag Studio
var result = await client.SendAsync("NEMR92943940", card, new Dictionary<string, string>
{
    ["state"] = "PRINTING", ["percent"] = "47", ["eta"] = "14:32",
});
Console.WriteLine($"{result.Image.Payload.Length} bytes, link closed: {result.Closed}");
```

`SendAsync` scans for the tag (Windows connects only to a tag it saw recently), picks its profile (the tag list,
else the advertisement), draws the design for that profile (scaled when the sizes differ, §6.9 "For a profile"),
turns, shifts and encodes it, connects, uploads and waits for Windows to close the link, which is when the tag
refreshes. It throws `TagProtocolException` for protocol and Bluetooth failures (the message says what to do),
`InvalidOperationException` when the tag's type is unknown and `OperationCanceledException` when cancelled.

The other forms:

```csharp
await client.SendAsync(tag, bitmap);                              // a TagBitmap you drew (top left of the drawing)
await client.SendImageAsync(tag, File.ReadAllBytes("logo.png"), dither: true);   // a picture, fitted
await client.SendAsync(tag, profile =>                            // draw for the tag's own size
{
    var c = new Canvas(profile);                                  // white, in the tag's colours
    c.Rect(0, 0, profile.Width, 24, Paint.Black);
    c.TextBox(6, 0, profile.Width - 12, 24, "CREALITY HI", new TextStyle(FontFace.Mech, Bold: true, Size: 16,
        VAlign: VAlign.Middle), Paint.White);
    c.Bar(6, 40, profile.Width - 12, 16, 47, 100, Paint.Red);
    return c.Bitmap;
});
var scan = await client.ScanAsync(TimeSpan.FromSeconds(10));      // FoundTag: name, address, RSSI, advertisement
```

### Options, progress, cancel

```csharp
var options = new SendOptions
{
    Simulate = true,           // a simulated tag: the whole protocol, no Bluetooth (tests, CI)
    NoSend = false,            // true: draw and encode only (Result.Image has the drawing and the bytes)
    Type = null,               // "0033", "410B", "PSJ-213"... when neither the tag list nor the advertisement gives it
    Mirror = null, Shift = null, Invert = null, ScanSize = null,   // override the tag list's settings
    ScanTime = TimeSpan.FromSeconds(8),
};
var progress = new Progress<SendProgress>(p => Console.WriteLine($"{p.Stage}: {p.Message}"));  // Part / PartCount
using var cts = new CancellationTokenSource(TimeSpan.FromMinutes(1));
var r = await client.SendAsync("NEMR92129491", card, values: null, options, progress, cts.Token);
```

`client.Log = s => ...` receives every protocol packet in hexadecimal. `client.Decoder` decodes the pictures of image
elements (WIC by default).

### Drawing and designs in code

- `Canvas` draws with the rules of §6, so what it draws is what Tag Studio and the C++ library draw: `Rect`,
  `Ellipse`, `Line`, `Bar`, `Text` (at a baseline), `TextBox` (aligned, wrapped, fitted), `Image` (a picture, with
  the image element's options), `Blit`, `Pixel`, `Clear`. Colours are `Paint.Black`, `White`, `Red`, `Yellow`
  (`None` for no fill or stroke). A colour the canvas lacks becomes its other colour, else black (§6.1):
  `new Canvas(profile)` and `RenderOptions.For(profile)` take the tag's colours; `new Canvas(w, h)` has all four, and
  a black-and-white canvas is `new Canvas(w, h, Ink.White, hasRed: false, hasYellow: false)`.
  `TagBitmap.ForColors(hasRed, hasYellow)` and `TagBitmap.Fit(ink, hasRed, hasYellow)` apply the same rule to a
  drawing; `TagClient` does it before every send.
- `Design` is the `.eptag` document: `DesignJson.Load / Save / Parse / Write`, `Elements` (`TextElement`,
  `RectElement`, `EllipseElement`, `LineElement`, `ImageElement`, `BitmapElement`, `BarElement`), `Values` (the sample
  values), `PlaceholderKeys()`, `ScaleTo(w, h)`, `Find<T>(id)` to change an element before drawing.
- `DesignRenderer.Render(design, values)` gives the `TagBitmap` at the design's size;
  `DesignRenderer.RenderForProfile(design, profile, values)` gives it at a tag's size.
- `QuickDesigns.TestPattern(profile)` (a yellow block when the tag has yellow), `QuickDesigns.Text("L1|!L2", profile)`
  (a line starting with `!` is red),
  `QuickDesigns.Image(file, profile, dither)` and `Templates.Load("status")` (message, badge, price, shelf, status).
- A picture you put in a design: store it as `PictureFile.ToDesignPng(image)` (§5 "Pictures") so the C++ library
  draws it the same.

### The concept on Windows

The same status card can be filled from a Windows program, for example a print-farm dashboard that already polls the
printers:

```csharp
var client = new TagClient();                                    // the user's tag list
var card = DesignJson.Load(@"C:\cards\status.eptag");
TagBitmap? last = null;
while (!stop.IsCancellationRequested)
{
    var v = new Dictionary<string, string> { ["state"] = s.State, ["percent"] = s.Percent.ToString() };
    var profile = TagRegistry.ResolveProfile(client.Registry.Find("NEMR92943940"), null).Profile;
    var bitmap = DesignRenderer.RenderForProfile(card, profile, v);
    if (last is null || !bitmap.Pixels.AsSpan().SequenceEqual(last.Pixels))
    {
        try { await client.SendAsync("NEMR92943940", bitmap); last = bitmap; }
        catch (Exception ex) when (ex is TagProtocolException or OperationCanceledException) { /* next tick */ }
    }
    await Task.Delay(TimeSpan.FromMinutes(5), stop);
}
```

### The `eptag.exe` command line (Windows)

`src/EPaperTags.Cli` (the 2026-12-02 console app, translated; the Portuguese command and option names still work):

```
eptag list [--seconds N]
eptag send --tag NAME (--design FILE [--set KEY=VALUE]... | --image FILE [--dither] | --text "L1|!L2" | --test)
           [--preview OUT.png] [--no-send] [--simulate] [--verbose]
eptag text "L1|!L2" --tag NAME          eptag image photo.png --tag NAME          eptag test --tag NAME
eptag design status.eptag --tag NAME --set percent=47
```

Other options: `--address`, `--type`, `--resolution 128x296`, `--mirror auto|on|off`, `--shift N`, `--invert`. Exit
codes: 0 done, 1 failed, 2 bad options, 3 protocol error, 130 cancelled. `eptag help` lists everything.
