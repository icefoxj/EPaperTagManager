using System.Text;
using EPaperTags.Core.Codec;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using EPaperTags.Core.Rendering;

namespace EPaperTags.Tests;

/// <summary>
/// The render fixtures of testdata/render/: designs and the images the C# renderer draws from them (PPM, pure white,
/// black, red and yellow). The C++ library's tests draw the same designs and must get the same pixels (docs/design.md §6).
/// Run with <c>EPTAG_WRITE_FIXTURES=&lt;repo&gt;/testdata/render</c> to write them again after a deliberate change.
/// </summary>
public class RenderFixtures
{
    private static string RenderFolder => Path.Combine(GoldenFiles.Folder, "render");

    /// <summary>
    /// The fixture designs, by file name (without extension), the values each is drawn with and the colours of the
    /// tag it is drawn for (red, yellow).
    /// </summary>
    public static IEnumerable<(string Name, Design Design, Dictionary<string, string>? Values, bool Red, bool Yellow)> All()
    {
        yield return ("shapes", Shapes(), null, true, true);
        yield return ("shapes-bw", Shapes(), null, false, false);
        yield return ("text-sans", TextSans(), null, true, true);
        yield return ("text-tech", TextTech(), null, true, true);
        yield return ("text-mech", TextMech(), null, true, true);
        yield return ("text-layout", TextLayout(), null, true, true);
        yield return ("bars", Bars(), new() { ["a"] = "47", ["b"] = " 12,5 ", ["show"] = "yes", ["hide"] = "Off" }, true, true);
        yield return ("image", Images(), null, true, true);
        yield return ("image-bw", Images(), null, false, false);
        yield return ("bitmap", Bitmaps(), null, true, true);
        foreach (string t in Templates.Names)
        {
            yield return ($"template-{t}", Templates.Load(t), null, true, true);
            yield return ($"template-{t}-250x122", Templates.Load(t).ScaleTo(250, 122), null, true, true);
        }

        var tagA = ProfileCatalog.ForType(0x0033).Profile;
        var tagB = ProfileCatalog.ForType(0x410B).Profile;
        var psj213 = XteCatalog.ByName("PSJ-213")!.Profile;
        yield return ("testpattern-0033", QuickDesigns.TestPattern(tagA), null, true, true);
        yield return ("testpattern-410B", QuickDesigns.TestPattern(tagB), null, true, true);
        yield return ("testpattern-psj213", QuickDesigns.TestPattern(psj213), null, true, true);
        yield return ("textcard-0033", QuickDesigns.Text("HELLO|!SALE 50%|ET-01", tagA), null, true, true);
        yield return ("textcard-410B", QuickDesigns.Text("Gicisky tag B", tagB), null, true, true);

        // The four inks, and the same design on tags with fewer colours (docs/design.md §6.1).
        yield return ("colors", Colors(), null, true, true);
        yield return ("colors-bwr", Colors(), null, true, false);
        yield return ("colors-bwy", Colors(), null, false, true);
        yield return ("colors-bw", Colors(), null, false, false);
    }

    private static Design Shapes()
    {
        var d = new Design(296, 128) { Name = "Shapes" };
        var e = d.Elements;
        e.Add(new RectElement { X = 2, Y = 2, W = 60, H = 40, Fill = Paint.None, Stroke = Paint.Black, StrokeWidth = 1 });
        e.Add(new RectElement { X = 70, Y = 2, W = 60, H = 40, Fill = Paint.Red, Stroke = Paint.Black, StrokeWidth = 3, Cut = 10 });
        e.Add(new RectElement { X = 138, Y = 2, W = 41, H = 31, Fill = Paint.Black, Stroke = Paint.None, Cut = 7 });
        e.Add(new RectElement { X = 186, Y = 2, W = 50, H = 50, Fill = Paint.White, Stroke = Paint.Red, StrokeWidth = 5, Cut = 3 });
        e.Add(new RectElement { X = 280, Y = -10, W = 30, H = 30, Fill = Paint.Black, Stroke = Paint.None }); // clipped
        e.Add(new EllipseElement { X = 2, Y = 50, W = 61, H = 41, Fill = Paint.None, Stroke = Paint.Black, StrokeWidth = 1 });
        e.Add(new EllipseElement { X = 70, Y = 50, W = 40, H = 40, Fill = Paint.Red, Stroke = Paint.Black, StrokeWidth = 4 });
        e.Add(new EllipseElement { X = 116, Y = 56, W = 7, H = 5, Fill = Paint.Black, Stroke = Paint.None });
        e.Add(new EllipseElement { X = 128, Y = 50, W = 50, H = 30, Fill = Paint.Black, Stroke = Paint.Red, StrokeWidth = 20 });
        e.Add(new LineElement { X1 = 2, Y1 = 100, X2 = 120, Y2 = 100, StrokeWidth = 1 });
        e.Add(new LineElement { X1 = 2, Y1 = 106, X2 = 120, Y2 = 106, StrokeWidth = 2 });
        e.Add(new LineElement { X1 = 2, Y1 = 114, X2 = 120, Y2 = 125, StrokeWidth = 3, Stroke = Paint.Red });
        e.Add(new LineElement { X1 = 186, Y1 = 60, X2 = 290, Y2 = 124, StrokeWidth = 1 });
        e.Add(new LineElement { X1 = 290, Y1 = 60, X2 = 186, Y2 = 124, StrokeWidth = 4 });
        e.Add(new LineElement { X1 = 240, Y1 = 58, X2 = 240, Y2 = 126, StrokeWidth = 5, Stroke = Paint.Red });
        e.Add(new LineElement { X1 = 140, Y1 = 100, X2 = 140, Y2 = 100, StrokeWidth = 6 }); // a dot
        e.Add(new LineElement { X1 = 150, Y1 = 90, X2 = 175, Y2 = 125, StrokeWidth = 2 });
        return d;
    }

    private static Design TextSans()
    {
        var d = new Design(296, 128, Paint.White) { Name = "Sans" };
        var e = d.Elements;
        e.Add(Txt(2, 0, 292, 14, "Barlow 10 px: The quick brown fox 0123456789", FontFace.Sans, false, 10));
        e.Add(Txt(2, 13, 292, 16, "Barlow 12 px bold: Açúcar, Ünïcode ½ ° € £", FontFace.Sans, true, 12));
        e.Add(Txt(2, 28, 292, 22, "Medium 18: ÉTIQUETA {x}", FontFace.Sans, false, 18, Paint.Red));
        e.Add(Txt(2, 50, 292, 40, "BOLD 36 g&Q", FontFace.Sans, true, 36));
        e.Add(Txt(2, 86, 292, 42, "Wrjy 40 AVA", FontFace.Sans, false, 40));
        return d;
    }

    private static Design TextTech()
    {
        var d = new Design(296, 128, Paint.Red) { Name = "Tech" };
        var e = d.Elements;
        e.Add(new RectElement { X = 4, Y = 4, W = 288, H = 120, Fill = Paint.White, Stroke = Paint.Black, StrokeWidth = 2, Cut = 12 });
        e.Add(Txt(12, 8, 276, 16, "Chakra Petch 11: ET-01 TAG STUDIO 2026", FontFace.Tech, false, 11));
        e.Add(Txt(12, 24, 276, 30, "47% ETA 14:32", FontFace.Tech, true, 26));
        e.Add(Txt(12, 54, 276, 66, "1:25", FontFace.Tech, true, 64, Paint.Red));
        return d;
    }

    private static Design TextMech()
    {
        var d = new Design(296, 128, Paint.Black) { Name = "Mech" };
        var e = d.Elements;
        e.Add(Txt(4, 2, 288, 12, "MECH 10: ABCDEFGHIJKLMNOPQRSTUVWXYZ", FontFace.Mech, false, 10, Paint.White));
        e.Add(Txt(4, 16, 288, 16, "mech 14 lower: 0123456789 -/.:<>+%°", FontFace.Mech, false, 14, Paint.White));
        e.Add(Txt(4, 34, 288, 16, ",!'\"()=?_*[]&# éß", FontFace.Mech, true, 14, Paint.Red));
        e.Add(Txt(4, 54, 288, 34, "ET-01 // TAG", FontFace.Mech, true, 32, Paint.White));
        e.Add(Txt(4, 90, 288, 36, "NO BOLD 30", FontFace.Mech, false, 30, Paint.Red));
        return d;
    }

    private static Design TextLayout()
    {
        var d = new Design(296, 128) { Name = "Layout" };
        var e = d.Elements;
        void Box(int x, int y, int w, int h) => e.Add(new RectElement { X = x, Y = y, W = w, H = h, Stroke = Paint.Red, StrokeWidth = 1 });
        Box(2, 2, 140, 60);
        e.Add(new TextElement
        {
            X = 2, Y = 2, W = 140, H = 60, Text = "Wrapped text in a box that is narrow\n\nafter an empty line", Wrap = true,
            Size = 13, Align = HAlign.Center, VAlign = VAlign.Middle,
        });
        Box(150, 2, 144, 60);
        e.Add(new TextElement
        {
            X = 150, Y = 2, W = 144, H = 60, Text = "FIT THIS LONG LINE\nAND THIS", Fit = true, Size = 40, Bold = true,
            Align = HAlign.Right, VAlign = VAlign.Bottom,
        });
        Box(2, 66, 140, 60);
        e.Add(new TextElement
        {
            X = 2, Y = 66, W = 140, H = 60, Text = "spaced  lines\r\nkeep   spaces", Size = 16, LineSpacing = 1.5,
            Font = FontFace.Tech,
        });
        Box(150, 66, 144, 60);
        e.Add(new TextElement
        {
            X = 150, Y = 66, W = 144, H = 60, Text = "WRAP + FIT WITH MECH LETTERS AND MORE WORDS", Wrap = true, Fit = true,
            Size = 30, Font = FontFace.Mech, Align = HAlign.Center, VAlign = VAlign.Middle,
        });
        return d;
    }

    private static Design Bars()
    {
        var d = new Design(296, 128) { Name = "Bars" };
        d.Values["a"] = "10";
        d.Values["c"] = "80";
        var e = d.Elements;
        e.Add(new BarElement { X = 4, Y = 4, W = 288, H = 16, Value = "{a}", StrokeWidth = 2 });
        e.Add(new BarElement { X = 4, Y = 24, W = 288, H = 16, Value = "{b}", Max = 50, Fill = Paint.Red });
        e.Add(new BarElement { X = 4, Y = 44, W = 288, H = 16, Value = "{c}", Stroke = Paint.None, Fill = Paint.Red });
        e.Add(new BarElement { X = 4, Y = 64, W = 288, H = 12, Value = "47%" });
        e.Add(new BarElement { X = 4, Y = 80, W = 288, H = 12, Value = "150", StrokeWidth = 3 });
        e.Add(new TextElement { X = 4, Y = 96, W = 140, H = 14, Text = "shown {a}% {{a}} {missing} {open", Size = 12, ShowIf = "show" });
        e.Add(new TextElement { X = 150, Y = 96, W = 140, H = 14, Text = "hidden", Size = 12, ShowIf = "hide" });
        e.Add(new RectElement { X = 4, Y = 112, W = 40, H = 12, Fill = Paint.Black, ShowIf = "c" });
        e.Add(new RectElement { X = 50, Y = 112, W = 40, H = 12, Fill = Paint.Black, ShowIf = "nothing" });
        return d;
    }

    /// <summary>A 64 × 48 test picture: a grey ramp, a red patch, a dark ring and a half-transparent band.</summary>
    public static byte[] TestPicture()
    {
        var img = new RgbaImage(64, 48);
        for (int y = 0; y < 48; y++)
        {
            for (int x = 0; x < 64; x++)
            {
                int o = (y * 64 + x) * 4;
                byte g = (byte)(x * 4);
                byte r = g, gg = g, b = g, a = 255;
                if (x >= 40 && y < 20)
                {
                    r = 230;
                    gg = (byte)(40 + y * 4);
                    b = 30;
                }

                int dx = x - 20, dy = y - 30;
                int q = dx * dx + dy * dy;
                if (q >= 64 && q <= 144)
                {
                    r = gg = b = 20;
                }

                if (y >= 42)
                {
                    r = 0;
                    gg = 0;
                    b = 160;
                    a = (byte)(x * 4);
                }

                img.Pixels[o] = r;
                img.Pixels[o + 1] = gg;
                img.Pixels[o + 2] = b;
                img.Pixels[o + 3] = a;
            }
        }

        return PngCodec.Encode(img);
    }

    private static Design Images()
    {
        var pic = TestPicture();
        var d = new Design(296, 128) { Name = "Images" };
        var e = d.Elements;
        e.Add(new ImageElement { X = 0, Y = 0, W = 96, H = 64, Source = pic });
        e.Add(new ImageElement { X = 100, Y = 0, W = 96, H = 40, Source = pic, Fit = ImageFit.Cover, Dither = false });
        e.Add(new ImageElement { X = 200, Y = 0, W = 96, H = 64, Source = pic, Fit = ImageFit.Stretch, Red = false });
        e.Add(new ImageElement { X = 0, Y = 66, W = 70, H = 62, Source = pic, Brightness = 30, Contrast = 40 });
        e.Add(new ImageElement { X = 74, Y = 66, W = 70, H = 62, Source = pic, Brightness = -20, Contrast = -50, Threshold = 100 });
        e.Add(new ImageElement { X = 148, Y = 66, W = 148, H = 62, Source = pic, Invert = true, Fit = ImageFit.Cover });
        return d;
    }

    private static Design Bitmaps()
    {
        var d = new Design(296, 128) { Name = "Bitmap" };
        d.Elements.Add(new RectElement { X = 0, Y = 0, W = 296, H = 64, Fill = Paint.Black, Stroke = Paint.None });
        var b = new BitmapElement { Id = "paint", X = 10, Y = 10, W = 37, H = 100 };
        b.Reset();
        for (int y = 0; y < b.H; y++)
        {
            for (int x = 0; x < b.W; x++)
            {
                b[x, y] = (byte)((x + y) % 4);
            }
        }

        d.Elements.Add(b);
        var b2 = (BitmapElement)b.Clone();
        b2.X = 280;
        b2.Y = 100;
        d.Elements.Add(b2); // clipped
        return d;
    }

    /// <summary>
    /// A 64 × 48 picture with yellows: patches of pure yellow, gold, pale yellow (white), khaki (yellow), orange (red),
    /// red, olive (grey) and a light yellow (yellow) over the top half; a grey ramp with a yellow stripe below.
    /// </summary>
    public static byte[] TestPictureBwry()
    {
        Rgb[] patches =
        [
            new(255, 255, 0), new(255, 215, 0), new(255, 255, 150), new(200, 190, 90),
            new(255, 150, 0), new(230, 30, 30), new(150, 150, 0), new(255, 255, 120),
        ];
        var img = new RgbaImage(64, 48);
        for (int y = 0; y < 48; y++)
        {
            for (int x = 0; x < 64; x++)
            {
                byte g = (byte)(x * 4);
                var c = y < 24 ? patches[x / 8] : Math.Abs(x - (y - 24) * 2) < 4 ? new Rgb(250, 230, 20) : new Rgb(g, g, g);
                int o = (y * 64 + x) * 4;
                img.Pixels[o] = c.R;
                img.Pixels[o + 1] = c.G;
                img.Pixels[o + 2] = c.B;
                img.Pixels[o + 3] = 255;
            }
        }

        return PngCodec.Encode(img);
    }

    /// <summary>Every element in yellow beside the other inks, on a yellow background with a white panel.</summary>
    private static Design Colors()
    {
        var pic = TestPictureBwry();
        var d = new Design(296, 128, Paint.Yellow) { Name = "Colours" };
        var e = d.Elements;
        e.Add(new RectElement { X = 4, Y = 4, W = 288, H = 120, Fill = Paint.White, Stroke = Paint.None });
        e.Add(new RectElement { X = 8, Y = 8, W = 50, H = 30, Fill = Paint.Yellow, Stroke = Paint.Black, StrokeWidth = 2, Cut = 6 });
        e.Add(new RectElement { X = 62, Y = 8, W = 50, H = 30, Fill = Paint.Red, Stroke = Paint.Yellow, StrokeWidth = 4 });
        e.Add(new EllipseElement { X = 116, Y = 8, W = 40, H = 30, Fill = Paint.Yellow, Stroke = Paint.Red, StrokeWidth = 3 });
        e.Add(new LineElement { X1 = 8, Y1 = 44, X2 = 150, Y2 = 52, Stroke = Paint.Yellow, StrokeWidth = 3 });
        e.Add(Txt(8, 54, 150, 26, "YELLOW 47%", FontFace.Tech, true, 22, Paint.Yellow));
        e.Add(new BarElement { X = 8, Y = 82, W = 150, H = 12, Value = "60", Fill = Paint.Yellow, Stroke = Paint.Red, StrokeWidth = 2 });
        var b = new BitmapElement { Id = "paint", X = 8, Y = 98, W = 150, H = 22 };
        b.Reset();
        for (int y = 0; y < b.H; y++)
        {
            for (int x = 0; x < b.W; x++)
            {
                b[x, y] = (byte)((x / 3 + y / 3) % 5);
            }
        }

        e.Add(b);
        e.Add(new ImageElement { X = 162, Y = 8, W = 64, H = 48, Source = pic, Dither = false });
        e.Add(new ImageElement { X = 228, Y = 8, W = 64, H = 48, Source = pic, Yellow = false, Dither = false });
        e.Add(new ImageElement { X = 162, Y = 60, W = 64, H = 60, Source = pic, Fit = ImageFit.Stretch });
        e.Add(new ImageElement { X = 228, Y = 60, W = 64, H = 60, Source = pic, Invert = true, Fit = ImageFit.Cover });
        return d;
    }

    private static TextElement Txt(int x, int y, int w, int h, string text, FontFace f, bool bold, int size, Paint c = Paint.Black) =>
        new() { X = x, Y = y, W = w, H = h, Text = text, Font = f, Bold = bold, Size = size, Color = c };

    // ---------------------------------------------------------------- PPM

    public static byte[] EncodePpm(TagBitmap b)
    {
        var header = Encoding.ASCII.GetBytes($"P6\n{b.Width} {b.Height}\n255\n");
        var data = new byte[header.Length + b.Pixels.Length * 3];
        header.CopyTo(data, 0);
        for (int i = 0; i < b.Pixels.Length; i++)
        {
            var (r, g, bl) = b.Pixels[i] switch
            {
                Ink.Black => ((byte)0, (byte)0, (byte)0),
                Ink.Red => ((byte)255, (byte)0, (byte)0),
                Ink.Yellow => ((byte)255, (byte)255, (byte)0),
                _ => ((byte)255, (byte)255, (byte)255),
            };
            data[header.Length + i * 3] = r;
            data[header.Length + i * 3 + 1] = g;
            data[header.Length + i * 3 + 2] = bl;
        }

        return data;
    }

    public static TagBitmap DecodePpm(byte[] data)
    {
        // "P6\n<w> <h>\n255\n" then RGB
        int p = 0;
        string Token()
        {
            while (char.IsWhiteSpace((char)data[p]))
            {
                p++;
            }

            int s = p;
            while (!char.IsWhiteSpace((char)data[p]))
            {
                p++;
            }

            return Encoding.ASCII.GetString(data, s, p - s);
        }

        Assert.Equal("P6", Token());
        int w = int.Parse(Token()), h = int.Parse(Token());
        Assert.Equal("255", Token());
        p++;
        var b = new TagBitmap(w, h);
        for (int i = 0; i < w * h; i++)
        {
            byte r = data[p + i * 3], g = data[p + i * 3 + 1], bl = data[p + i * 3 + 2];
            b.Pixels[i] = r == 255 && g == 255 ? (bl == 255 ? Ink.White : Ink.Yellow) : r == 255 ? Ink.Red : Ink.Black;
        }

        return b;
    }

    // ---------------------------------------------------------------- tests

    public static TheoryData<string> Names()
    {
        var data = new TheoryData<string>();
        foreach (var f in All())
        {
            data.Add(f.Name);
        }

        return data;
    }

    [Theory]
    [MemberData(nameof(Names))]
    public void DrawsTheFixtureDesignLikeItsImage(string name)
    {
        var fixture = All().Single(f => f.Name == name);
        string designPath = Path.Combine(RenderFolder, name + ".eptag");
        string imagePath = Path.Combine(RenderFolder, name + ".ppm");
        Assert.True(File.Exists(designPath), $"Missing fixture {designPath}: run with EPTAG_WRITE_FIXTURES.");

        // The fixture file reads back as the design built in code...
        var design = DesignJson.Load(designPath);
        Assert.Equal(DesignJson.Write(fixture.Design), DesignJson.Write(design));

        // ...and draws its image.
        var drawn = DesignRenderer.Render(design, fixture.Values, new RenderOptions { Red = fixture.Red, Yellow = fixture.Yellow });
        var expected = DecodePpm(File.ReadAllBytes(imagePath));
        Assert.Equal(expected.Width, drawn.Width);
        Assert.Equal(expected.Height, drawn.Height);
        int diff = 0, first = -1;
        for (int i = 0; i < drawn.Pixels.Length; i++)
        {
            if (drawn.Pixels[i] != expected.Pixels[i])
            {
                diff++;
                first = first < 0 ? i : first;
            }
        }

        Assert.True(diff == 0, $"{diff} pixels differ, the first at ({first % drawn.Width}, {first / drawn.Width}).");
    }

    /// <summary>Writes the fixtures (designs, PPMs, and PNGs to look at) when EPTAG_WRITE_FIXTURES names a folder.</summary>
    [Fact]
    public void WriteFixturesWhenAsked()
    {
        string? folder = Environment.GetEnvironmentVariable("EPTAG_WRITE_FIXTURES");
        if (string.IsNullOrEmpty(folder))
        {
            return;
        }

        Directory.CreateDirectory(folder);
        string preview = Path.Combine(folder, "..", "..", "artifacts", "render-preview");
        Directory.CreateDirectory(preview);
        var values = new StringBuilder("# The tag's colours (red, yellow) and the values each fixture is drawn with (key=value)\n");
        foreach (var (name, design, vals, red, yellow) in All())
        {
            DesignJson.Save(design, Path.Combine(folder, name + ".eptag"));
            var bmp = DesignRenderer.Render(design, vals, new RenderOptions { Red = red, Yellow = yellow });
            File.WriteAllBytes(Path.Combine(folder, name + ".ppm"), EncodePpm(bmp));
            PngCodec.Save(Scale(bmp.ToRgba(), 3), Path.Combine(preview, name + ".png"));
            values.Append(name).Append(": red=").Append(red ? "1" : "0").Append(" yellow=").Append(yellow ? "1" : "0");
            if (vals is not null)
            {
                foreach (var (k, v) in vals)
                {
                    values.Append(' ').Append(k).Append('=').Append(Uri.EscapeDataString(v));
                }
            }

            values.Append('\n');
        }

        File.WriteAllText(Path.Combine(folder, "fixtures.txt"), values.ToString());
    }

    private static RgbaImage Scale(RgbaImage src, int k)
    {
        var dst = new RgbaImage(src.Width * k, src.Height * k);
        for (int y = 0; y < dst.Height; y++)
        {
            for (int x = 0; x < dst.Width; x++)
            {
                Array.Copy(src.Pixels, ((y / k) * src.Width + x / k) * 4, dst.Pixels, (y * dst.Width + x) * 4, 4);
            }
        }

        return dst;
    }
}
