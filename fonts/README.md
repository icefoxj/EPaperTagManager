# Fonts

The two TrueType families the tag renderer draws with (docs/design.md §6.5). Both libraries embed these exact files,
so C# and C++ draw text from identical data: the .NET core as resources (`src/EPaperTags.Core`), the C++ library as
C arrays in `lib/eptag/src/fonts_data.inc`, written by `tools/embed_fonts.py`. Run that script after changing a file
here, then rewrite the render fixtures (`EPTAG_WRITE_FIXTURES=1 dotnet test`) and run both test suites.

| Face in a design | File | Family | Licence |
| --- | --- | --- | --- |
| `sans` | `BarlowSemiCondensed-Medium.ttf` | Barlow Semi Condensed Medium | SIL OFL 1.1, `OFL-Barlow.txt` |
| `sans`, bold | `BarlowSemiCondensed-Bold.ttf` | Barlow Semi Condensed Bold | SIL OFL 1.1, `OFL-Barlow.txt` |
| `tech` | `ChakraPetch-Medium.ttf` | Chakra Petch Medium | SIL OFL 1.1, `OFL-ChakraPetch.txt` |
| `tech`, bold | `ChakraPetch-Bold.ttf` | Chakra Petch Bold | SIL OFL 1.1, `OFL-ChakraPetch.txt` |

The files come unchanged from the Google Fonts repository (https://github.com/google/fonts, folders
`ofl/barlowsemicondensed` and `ofl/chakrapetch`), downloaded on 2026-12-02.

| File | SHA-256 |
| --- | --- |
| `BarlowSemiCondensed-Bold.ttf` | `fd0e09be1f659afeaf1d8731c2321b20db7e80155f871e0167d9878d23842d13` |
| `BarlowSemiCondensed-Medium.ttf` | `6b94e5854aee8e1e88b804e0b9034f430a483b8fa49dee4f982a9693e0a9a02f` |
| `ChakraPetch-Bold.ttf` | `1d3623d3925a909f87c2331699a7c9a4d14c31d78f03a91c9811946f70743119` |
| `ChakraPetch-Medium.ttf` | `1c8ed3f0ec07450a3d673784066a814524160289dcf4c95001c82649b89bf554` |

The third face, `mech`, is the house stroke font: a glyph table in code (`src/EPaperTags.Core/Text/MechGlyphs.cs`
and its C++ copy in `lib/eptag`), not a file.
