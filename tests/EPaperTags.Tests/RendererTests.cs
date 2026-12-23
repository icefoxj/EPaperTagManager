using EPaperTags.Core.Codec;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using EPaperTags.Core.Rendering;
using EPaperTags.Core.Text;

namespace EPaperTags.Tests;

public class RasterTests
{
    private static int Count(TagBitmap b, Ink ink) => b.Count(ink);

    [Fact]
    public void AOnePixelFrameCoversTheBorderOnly()
    {
        var b = new TagBitmap(20, 10);

        Raster.Rect(b, 0, 0, 20, 10, null, Ink.Black, 1, 0);

        Assert.Equal(2 * 20 + 2 * 8, Count(b, Ink.Black));
        Assert.Equal(Ink.Black, b[0, 0]);
        Assert.Equal(Ink.Black, b[19, 9]);
        Assert.Equal(Ink.White, b[1, 1]);
    }

    [Fact]
    public void FillThenStrokeInsideTheBox()
    {
        var b = new TagBitmap(10, 10);

        Raster.Rect(b, 1, 1, 8, 8, Ink.Red, Ink.Black, 2, 0);

        Assert.Equal(Ink.White, b[0, 0]);
        Assert.Equal(Ink.Black, b[1, 1]);
        Assert.Equal(Ink.Black, b[2, 2]);
        Assert.Equal(Ink.Red, b[3, 3]);
        Assert.Equal(16, Count(b, Ink.Red));
    }

    [Fact]
    public void ACutRemovesTheCornersAt45Degrees()
    {
        var b = new TagBitmap(20, 20);

        Raster.Rect(b, 0, 0, 20, 20, Ink.Black, null, 0, 4);

        // Pixel (i, j) is inside when (i + 0.5) + (j + 0.5) >= 4, i.e. i + j >= 3.
        Assert.Equal(Ink.White, b[0, 0]);
        Assert.Equal(Ink.White, b[2, 0]);
        Assert.Equal(Ink.Black, b[3, 0]);
        Assert.Equal(Ink.Black, b[0, 3]);
        Assert.Equal(Ink.White, b[19, 0]);
        Assert.Equal(Ink.White, b[19, 19]);
        Assert.Equal(400 - 4 * 6, Count(b, Ink.Black));
    }

    [Fact]
    public void ATwoPixelLineCoversTwoRows()
    {
        var b = new TagBitmap(20, 10);

        Raster.Line(b, 2, 5, 17, 5, 2, Ink.Black);

        for (int x = 0; x < 20; x++)
        {
            Assert.Equal(Ink.White, b[x, 3]);
            Assert.Equal(Ink.White, b[x, 6]);
        }

        // Square ends reach 1 px past each end centre: x from 1.5 to 18.5, half-open, so pixels 1 to 17.
        Assert.Equal(Ink.Black, b[1, 4]);
        Assert.Equal(Ink.Black, b[17, 5]);
        Assert.Equal(Ink.White, b[0, 5]);
        Assert.Equal(Ink.White, b[18, 5]);
        Assert.Equal(2 * 17, Count(b, Ink.Black));
    }

    [Fact]
    public void AOnePixelLineIsOnePixelPerStep()
    {
        var b = new TagBitmap(10, 10);

        Raster.Line(b, 0, 0, 9, 9, 1, Ink.Black);

        for (int i = 0; i < 10; i++)
        {
            Assert.Equal(Ink.Black, b[i, i]);
        }
    }

    [Fact]
    public void AnEllipseIsSymmetric()
    {
        var b = new TagBitmap(31, 21);

        Raster.Ellipse(b, 0, 0, 31, 21, Ink.Black, null, 0);

        for (int y = 0; y < 21; y++)
        {
            for (int x = 0; x < 31; x++)
            {
                Assert.Equal(b[x, y], b[30 - x, y]);
                Assert.Equal(b[x, y], b[x, 20 - y]);
            }
        }

        Assert.Equal(Ink.Black, b[15, 10]);
        Assert.Equal(Ink.White, b[0, 0]);
    }

    [Fact]
    public void TheEdgeFillerUsesTheNonZeroRule()
    {
        var f = new EdgeFiller();
        // Two squares wound the same way, one inside the other: non-zero fills the inner one too.
        void Square(double x0, double y0, double x1, double y1)
        {
            f.Add(x0, y0, x1, y0);
            f.Add(x1, y0, x1, y1);
            f.Add(x1, y1, x0, y1);
            f.Add(x0, y1, x0, y0);
        }

        Square(0, 0, 10, 10);
        Square(3, 3, 7, 7);
        var b = new TagBitmap(10, 10);

        f.Fill(b, Ink.Black);

        Assert.Equal(100, Count(b, Ink.Black));
    }

    [Fact]
    public void RoundingIsHalfUp()
    {
        Assert.Equal(3, Raster.RoundHalfUp(2.5));
        Assert.Equal(4, Raster.RoundHalfUp(3.5));
        Assert.Equal(-2, Raster.RoundHalfUp(-2.5));
    }
}

public class TextTests
{
    [Fact]
    public void TheEmbeddedFontsLoadAndHaveLatin1()
    {
        foreach (var face in new[] { FontFace.Sans, FontFace.Tech })
        {
            foreach (bool bold in new[] { false, true })
            {
                var font = FontLibrary.Get(face, bold)!;
                Assert.True(font.UnitsPerEm > 0);
                foreach (char c in "AZaz09%°ÇçÉéÜü×€")
                {
                    Assert.True(font.HasGlyph(c), $"{font.Name} has no glyph for {c}");
                }
            }
        }

        Assert.Null(FontLibrary.Get(FontFace.Mech, false));
    }

    [Fact]
    public void ALineIsAsWideAsItsAdvances()
    {
        var font = FontLibrary.Get(FontFace.Sans, false)!;
        double k = 20.0 / font.UnitsPerEm;
        double expected = 0;
        foreach (char c in "AB")
        {
            expected += font.AdvanceWidth(font.GlyphIndex(c)) * k;
        }

        Assert.Equal(expected, TextRenderer.MeasureLine("AB", FontFace.Sans, false, 20));
    }

    [Fact]
    public void CapitalsSitInsideTheLineBox()
    {
        // 20 px: baseline at 0.95 × 20 = 19, capitals 0.7 em tall: rows from about 5 to 18.
        var b = new TagBitmap(100, 30);

        TextRenderer.DrawBox(b, 0, 0, 100, 24, "HE", new TextStyle(Size: 20), Ink.Black);

        int top = int.MaxValue, bottom = -1;
        for (int y = 0; y < 30; y++)
        {
            for (int x = 0; x < 100; x++)
            {
                if (b[x, y] == Ink.Black)
                {
                    top = Math.Min(top, y);
                    bottom = Math.Max(bottom, y);
                }
            }
        }

        Assert.InRange(top, 3, 7);
        Assert.Equal(18, bottom);
    }

    [Fact]
    public void WrapBreaksBetweenWordsAndKeepsLongWordsAlone()
    {
        var lines = TextRenderer.Layout("aaa bbb  ccc\n\nDDDDDDDDDDDDDDDD e", FontFace.Sans, false, 16, true, 60);

        Assert.Equal(["aaa bbb", "ccc", "", "DDDDDDDDDDDDDDDD", "e"], lines);
    }

    [Fact]
    public void WithoutWrapEachParagraphIsOneLineWithItsSpaces()
    {
        var lines = TextRenderer.Layout("a  b\r\nc ", FontFace.Sans, false, 16, false, 10);

        Assert.Equal(["a  b", "c "], lines);
    }

    [Fact]
    public void FitShrinksUntilTheTextFits()
    {
        var st = new TextStyle(Size: 60, Fit: true, Bold: true);

        int s = TextRenderer.FitSize("WIDE TEXT HERE", st, 120, 100);

        Assert.True(s < 60);
        Assert.True(TextRenderer.MeasureLine("WIDE TEXT HERE", FontFace.Sans, true, s) <= 120);
        Assert.True(TextRenderer.MeasureLine("WIDE TEXT HERE", FontFace.Sans, true, s + 1) > 120);
        Assert.Equal(6, TextRenderer.FitSize(new string('W', 200), st, 50, 50));
    }

    [Fact]
    public void MechTextHasTheHouseMetrics()
    {
        // 20 px: weight round(1.8) = 2, unit (14 - 2) / 6 = 2; "I" is 0 columns: advance 2 + 2 = 4, width 4 - 2 = 2.
        Assert.Equal(2, TextRenderer.MeasureLine("I", FontFace.Mech, false, 20));
        Assert.Equal(4 + (4 * 2 + 4) - 2, TextRenderer.MeasureLine("IH", FontFace.Mech, false, 20));
        Assert.Equal(0, TextRenderer.MeasureLine("", FontFace.Mech, false, 20));
        Assert.Equal(MechGlyphs.Find('A'), MechGlyphs.Find('a'));
        Assert.Equal(MechGlyphs.Find(' '), MechGlyphs.Find('~'));
    }

    [Fact]
    public void ACharacterWithoutAGlyphUsesNotdef()
    {
        var font = FontLibrary.Get(FontFace.Sans, false)!;

        Assert.Equal(0, font.GlyphIndex(0x4E2D)); // 中
        Assert.True(TextRenderer.MeasureLine("中", FontFace.Sans, false, 16) > 0);
    }
}

public class DesignTests
{
    private static Design Sample()
    {
        var d = new Design(296, 128) { Name = "Sample", Tag = "NEMR92943940" };
        d.Values["state"] = "PRINTING";
        d.Values["percent"] = "47";
        d.Elements.Add(new RectElement { X = 0, Y = 0, W = 296, H = 26, Fill = Paint.Red, Stroke = Paint.None, Cut = 6 });
        d.Elements.Add(new TextElement { Id = "state", X = 6, Y = 2, W = 284, H = 22, Text = "{state}", Bold = true, Size = 20 });
        d.Elements.Add(new BarElement { X = 6, Y = 100, W = 284, H = 20, Value = "{percent}", ShowIf = "percent" });
        d.Elements.Add(new LineElement { X1 = 0, Y1 = 127, X2 = 295, Y2 = 127, StrokeWidth = 2 });
        return d;
    }

    [Fact]
    public void WritesAndReadsBackTheSameDesign()
    {
        var d = Sample();

        string json = DesignJson.Write(d);
        var back = DesignJson.Parse(json);

        Assert.Equal(json, DesignJson.Write(back));
        Assert.Equal("NEMR92943940", back.Tag);
        Assert.Equal(4, back.Elements.Count);
        Assert.Equal("47", back.Values["percent"]);
    }

    [Fact]
    public void ReadsTheExampleOfTheSpecWithDefaults()
    {
        const string json = """
            {
              "format": "eptag-design", "version": 1, "width": 296, "height": 128,
              "elements": [
                { "type": "rect", "x": 0, "y": 0, "w": 296, "h": 26.5, "fill": "red", "stroke": "none" },
                { "type": "text", "x": 6, "y": 2, "w": 284, "h": 22, "text": "{state}", "bold": true },
                { "type": "star", "x": 1 },
                { "type": "bar", "x": 1, "y": 1, "w": 10, "h": 4, "value": 47 },
              ]
            }
            """;

        var d = DesignJson.Parse(json);

        Assert.Equal(3, d.Elements.Count);
        Assert.Single(d.Warnings);
        var rect = Assert.IsType<RectElement>(d.Elements[0]);
        Assert.Equal(27, rect.H);
        Assert.Equal(1, rect.StrokeWidth);
        var text = Assert.IsType<TextElement>(d.Elements[1]);
        Assert.Equal(16, text.Size);
        Assert.Equal(FontFace.Sans, text.Font);
        Assert.Equal("47", Assert.IsType<BarElement>(d.Elements[2]).Value);
    }

    [Theory]
    [InlineData("""{ "format": "other", "width": 10, "height": 10 }""")]
    [InlineData("""{ "format": "eptag-design", "width": 0, "height": 10 }""")]
    [InlineData("""{ "format": "eptag-design", "width": 2000, "height": 10 }""")]
    [InlineData("""[1, 2]""")]
    [InlineData("""{ "format": """)]
    public void RejectsWhatIsNotADesign(string json)
    {
        Assert.Throws<DesignFormatException>(() => DesignJson.Parse(json));
    }

    [Fact]
    public void SubstitutesPlaceholdersLeftToRight()
    {
        var d = Sample();
        var given = new Dictionary<string, string> { ["state"] = "DONE", ["empty"] = "" };

        Assert.Equal("DONE 47% {x} {{y} }", d.Substitute("{state} {percent}% {x} {{{{y}} }}", given));
        Assert.Equal("[]", d.Substitute("[{empty}]", given));
        Assert.Equal("a {open", d.Substitute("a {open", given));
        Assert.Equal("PRINTING", d.Substitute("{state}", null));
    }

    [Theory]
    [InlineData("1", true)]
    [InlineData(" yes ", true)]
    [InlineData("", false)]
    [InlineData(" 0 ", false)]
    [InlineData("FALSE", false)]
    [InlineData("No", false)]
    [InlineData("off", false)]
    public void ShowIfTestsTheTrimmedValue(string value, bool shown)
    {
        var d = Sample();
        var e = new RectElement { ShowIf = "k" };

        Assert.Equal(shown, d.IsShown(e, new Dictionary<string, string> { ["k"] = value }));
        Assert.False(d.IsShown(e, null));
    }

    [Theory]
    [InlineData("47", 47)]
    [InlineData(" 12,5 ", 12.5)]
    [InlineData("-3e2", -300)]
    [InlineData("+7.25", 7.25)]
    [InlineData("47%", 0)]
    [InlineData(".5", 0)]
    [InlineData("5.", 0)]
    [InlineData("NaN", 0)]
    [InlineData("", 0)]
    public void ReadsBarValuesStrictly(string text, double value)
    {
        Assert.Equal(value, Design.ParseNumber(text));
    }

    [Fact]
    public void ListsThePlaceholderKeysInOrder()
    {
        var d = Sample();
        d.Elements.Add(new TextElement { Text = "{eta} {state} {{no}}" });

        Assert.Equal(["state", "percent", "eta"], d.PlaceholderKeys());
    }

    [Fact]
    public void ScalesToTagB()
    {
        var d = Sample().ScaleTo(250, 122);

        Assert.Equal(250, d.Width);
        Assert.Equal(122, d.Height);
        var rect = (RectElement)d.Elements[0];
        Assert.Equal(250, rect.W);
        Assert.Equal(25, rect.H); // 26 × 122 / 128 = 24.78
        Assert.Equal(5, rect.Cut); // 6 × 0.8446 = 5.07
        var text = (TextElement)d.Elements[1];
        Assert.Equal(17, text.Size); // 20 × 0.8446 = 16.9
        var line = (LineElement)d.Elements[3];
        Assert.Equal(249, line.X2);
        Assert.Equal(2, line.StrokeWidth);
    }

    [Fact]
    public void TheTemplatesLoadAndDraw()
    {
        foreach (string name in Templates.Names)
        {
            var d = Templates.Load(name);
            Assert.Empty(d.Warnings);
            Assert.Equal(296, d.Width);
            var b = DesignRenderer.Render(d);
            Assert.True(b.Count(Ink.Black) > 100, name);
        }
    }

    [Fact]
    public void TheStatusTemplateTakesTheValuesOfAnotherProgram()
    {
        var d = Templates.Load("status");
        var values = new Dictionary<string, string> { ["percent"] = "100", ["state"] = "DONE", ["error"] = "" };

        var withoutError = DesignRenderer.Render(d, values);
        values["error"] = "NOZZLE CLOG";
        var withError = DesignRenderer.Render(d, values);

        Assert.True(withError.Count(Ink.Red) > withoutError.Count(Ink.Red));
    }

    [Fact]
    public void RedBecomesBlackOnABlackAndWhiteTag()
    {
        var d = Sample();

        var b = DesignRenderer.Render(d, null, new RenderOptions { Red = false, Yellow = false });

        Assert.Equal(0, b.Count(Ink.Red));
        Assert.Equal(Ink.Black, b[100, 10]);
    }

    [Fact]
    public void ForTagBADesignOf296IsScaledToTheVisibleRows()
    {
        var profile = ProfileCatalog.ForType(0x410B).Profile;

        var b = DesignRenderer.RenderForProfile(Sample(), profile);

        Assert.Equal(250, b.Width);
        Assert.Equal(128, b.Height);
        for (int x = 0; x < 250; x++)
        {
            Assert.Equal(Ink.White, b[x, 127]);
        }
    }

    [Fact]
    public void TheTestPatternFitsEachProfile()
    {
        foreach (ushort type in ProfileCatalog.PickerTypes)
        {
            var profile = ProfileCatalog.ForType(type).Profile;
            var d = QuickDesigns.TestPattern(profile);
            var b = DesignRenderer.Render(d, null, new RenderOptions { Red = profile.HasSecondColor });
            Assert.Equal(profile.Width, b.Width);
            Assert.Equal(Ink.Black, b[0, 0]);
            Assert.Equal(Ink.Black, b[profile.Width - 1, profile.Height - 1]);
        }
    }

    [Fact]
    public void TheTextCardUsesOneSizeForAllLines()
    {
        var profile = ProfileCatalog.ForType(0x0033).Profile;

        var d = QuickDesigns.Text("A|!B", profile);

        var texts = d.Elements.Cast<TextElement>().ToList();
        Assert.Equal(2, texts.Count);
        Assert.Equal(texts[0].Size, texts[1].Size);
        Assert.Equal(Paint.Red, texts[1].Color);
        Assert.Equal("B", texts[1].Text);
        Assert.Equal(50, texts[0].Size); // row (128 - 8) / 2 = 60, 60 / 1.2 = 50
    }

    [Fact]
    public void BitmapPixelsRoundTrip()
    {
        var b = new BitmapElement { W = 5, H = 3 };
        b.Reset();
        b[4, 2] = BitmapElement.Red;
        b[0, 0] = BitmapElement.White;
        b[1, 0] = BitmapElement.Black;

        Assert.Equal(2, b.Stride);
        Assert.Equal(0b01_10_00_00, b.Data[0]);
        Assert.Equal(BitmapElement.Red, b[4, 2]);
        Assert.Equal(BitmapElement.Transparent, b[3, 2]);
        Assert.Equal(BitmapElement.Transparent, b[9, 9]);
    }
}

public class PngCodecTests
{
    [Fact]
    public void WritesAndReadsBackTheSamePixels()
    {
        var img = new RgbaImage(7, 5);
        new Random(1).NextBytes(img.Pixels);

        var back = PngCodec.Decode(PngCodec.Encode(img));

        Assert.Equal(img.Pixels, back.Pixels);
    }

    [Fact]
    public void TheTestPictureDrawsInsideItsBox()
    {
        var d = new Design(100, 60);
        d.Elements.Add(new ImageElement { X = 10, Y = 10, W = 50, H = 40, Source = RenderFixtures.TestPicture() });

        var b = DesignRenderer.Render(d);

        Assert.True(b.Count(Ink.Black) > 0);
        Assert.True(b.Count(Ink.Red) > 0);
        for (int y = 0; y < 60; y++)
        {
            Assert.Equal(Ink.White, b[5, y]);
            Assert.Equal(Ink.White, b[70, y]);
        }
    }
}
