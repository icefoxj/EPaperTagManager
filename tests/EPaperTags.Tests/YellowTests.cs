using EPaperTags.Core.Codec;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using EPaperTags.Core.Rendering;

namespace EPaperTags.Tests;

/// <summary>Yellow, the fourth ink (docs/design.md §5, §6.1, §6.6, §6.7): the Poshiji tags show it.</summary>
public class YellowTests
{
    [Theory]
    [InlineData(Ink.Yellow, true, true, Ink.Yellow)]
    [InlineData(Ink.Yellow, true, false, Ink.Red)]
    [InlineData(Ink.Yellow, false, true, Ink.Yellow)]
    [InlineData(Ink.Yellow, false, false, Ink.Black)]
    [InlineData(Ink.Red, true, false, Ink.Red)]
    [InlineData(Ink.Red, false, true, Ink.Yellow)]
    [InlineData(Ink.Red, false, false, Ink.Black)]
    [InlineData(Ink.White, false, false, Ink.White)]
    [InlineData(Ink.Black, true, true, Ink.Black)]
    public void AColourTheTagLacksBecomesItsOtherColourElseBlack(Ink ink, bool red, bool yellow, Ink shown) =>
        Assert.Equal(shown, TagBitmap.Fit(ink, red, yellow));

    [Fact]
    public void TheProfilesKnowTheirColours()
    {
        var psj = XteCatalog.ByName("PSJ-213")!.Profile;
        var tagA = ProfileCatalog.ForType(0x0033).Profile;
        Assert.True(psj.HasRed && psj.HasYellow);
        Assert.Equal("BWRY", psj.ColorLetters);
        Assert.True(tagA.HasRed);
        Assert.False(tagA.HasYellow);
        Assert.Equal("BWR", tagA.ColorLetters);
    }

    [Fact]
    public void ACanvasWithoutYellowDrawsItRed()
    {
        var bwr = new Canvas(10, 10, Ink.Yellow, hasRed: true, hasYellow: false);
        Assert.Equal(Ink.Red, bwr.Bitmap[0, 0]);
        bwr.Rect(2, 2, 4, 4, Paint.Yellow);
        Assert.Equal(Ink.Red, bwr.Bitmap[3, 3]);

        var bw = new Canvas(10, 10, Ink.White, hasRed: false, hasYellow: false);
        bw.Rect(2, 2, 4, 4, Paint.Yellow);
        Assert.Equal(Ink.Black, bw.Bitmap[3, 3]);

        var all = new Canvas(10, 10);
        all.Rect(2, 2, 4, 4, Paint.Yellow);
        Assert.Equal(Ink.Yellow, all.Bitmap[3, 3]);
    }

    [Fact]
    public void ABitmapElementKeepsYellowAsRedPlusItsBit()
    {
        var b = new BitmapElement { W = 10, H = 3 };
        b.Reset();
        Assert.False(b.HasYellow);

        b[9, 2] = BitmapElement.Yellow;
        b[0, 0] = BitmapElement.Red;
        Assert.Equal(BitmapElement.Yellow, b[9, 2]);
        Assert.Equal(BitmapElement.Red, b[0, 0]);
        Assert.True(b.HasYellow);
        Assert.Equal(2 * 3, b.YellowData.Length);
        // In the 2-bit data the pixel is red: a reader without yellow draws it red.
        Assert.Equal(3, (b.Data[2 * b.Stride + 2] >> 4) & 3);

        b[9, 2] = BitmapElement.Black;
        Assert.Equal(BitmapElement.Black, b[9, 2]);
        Assert.False(b.HasYellow);
    }

    [Fact]
    public void TheFileCarriesYellowOnlyWhenUsed()
    {
        var d = new Design(20, 10, Paint.Yellow);
        d.Elements.Add(new RectElement { W = 5, H = 5, Fill = Paint.Yellow, Stroke = Paint.Red });
        d.Elements.Add(new TextElement { Text = "x", Color = Paint.Yellow });
        d.Elements.Add(new ImageElement { Yellow = false });
        var plain = new BitmapElement { Id = "plain", W = 4, H = 2 };
        plain.Reset();
        plain[1, 1] = BitmapElement.Red;
        var painted = new BitmapElement { Id = "paint", W = 9, H = 2 };
        painted.Reset();
        painted[8, 1] = BitmapElement.Yellow;
        d.Elements.Add(plain);
        d.Elements.Add(painted);

        string json = DesignJson.Write(d);
        Assert.Contains("\"background\": \"yellow\"", json);
        Assert.Contains("\"yellow\": false", json);
        var back = DesignJson.Parse(json);

        Assert.Equal(Paint.Yellow, back.Background);
        Assert.Equal(Paint.Yellow, ((RectElement)back.Elements[0]).Fill);
        Assert.Equal(Paint.Yellow, ((TextElement)back.Elements[1]).Color);
        Assert.False(((ImageElement)back.Elements[2]).Yellow);
        Assert.Empty(((BitmapElement)back.Elements[3]).YellowData);
        Assert.Equal(BitmapElement.Yellow, ((BitmapElement)back.Elements[4])[8, 1]);
        Assert.Equal(json, DesignJson.Write(back));
    }

    [Fact]
    public void AShortYellowFieldIsPadded()
    {
        const string json = """
            { "format": "eptag-design", "version": 1, "width": 20, "height": 10,
              "elements": [ { "type": "bitmap", "x": 0, "y": 0, "w": 9, "h": 2, "data": "wAAAAAAA", "yellow": "wA==" } ] }
            """;
        var b = (BitmapElement)DesignJson.Parse(json).Elements[0];

        Assert.Equal(4, b.YellowData.Length);
        Assert.Equal(BitmapElement.Yellow, b[0, 0]);
        // The bit alone does not make yellow: the 2-bit value must be red.
        Assert.Equal(BitmapElement.Transparent, b[1, 0]);
    }

    [Fact]
    public void ScalingKeepsYellowPixels()
    {
        var d = new Design(20, 10);
        var b = new BitmapElement { W = 4, H = 4 };
        b.Reset();
        b[3, 3] = BitmapElement.Yellow;
        d.Elements.Add(b);

        var scaled = (BitmapElement)d.ScaleTo(40, 20).Elements[0];
        Assert.Equal(BitmapElement.Yellow, scaled[7, 7]);
        Assert.Equal(BitmapElement.Transparent, scaled[5, 5]);
    }

    [Fact]
    public void PicturesGetYellowOnlyOnATagWithYellow()
    {
        var image = RgbaImage.Filled(4, 1, Rgb.White);
        image.SetPixel(0, 0, new Rgb(255, 255, 0));
        image.SetPixel(1, 0, new Rgb(255, 215, 0));
        image.SetPixel(2, 0, new Rgb(255, 255, 150));
        image.SetPixel(3, 0, new Rgb(255, 150, 0));

        var four = BwrQuantizer.Reduce(image, allowRed: true, dither: false, allowYellow: true);
        Assert.Equal([Ink.Yellow, Ink.Yellow, Ink.White, Ink.Red], four.Pixels);

        var three = BwrQuantizer.Reduce(image, allowRed: true, dither: false);
        Assert.Equal([Ink.White, Ink.White, Ink.White, Ink.Red], three.Pixels);
    }

    [Fact]
    public void TheTestPatternShowsYellowOnATagWithYellow()
    {
        var psj = XteCatalog.ByName("PSJ-213")!.Profile;
        var tagA = ProfileCatalog.ForType(0x0033).Profile;
        Assert.Contains(QuickDesigns.TestPattern(psj).Elements, e => e is RectElement { Fill: Paint.Yellow });
        Assert.DoesNotContain(QuickDesigns.TestPattern(tagA).Elements, e => e is RectElement { Fill: Paint.Yellow });

        var drawn = DesignRenderer.RenderForProfile(QuickDesigns.TestPattern(psj), psj);
        Assert.Equal(Ink.Yellow, drawn[psj.Width - 90, psj.VisibleHeight - 26]);
    }

    [Fact]
    public void AYellowDrawingIsSentRedToATagWithRed()
    {
        var tagA = ProfileCatalog.ForType(0x0033).Profile;
        var drawing = new TagBitmap(tagA.Width, tagA.Height, Ink.Yellow).ForColors(tagA.HasRed, tagA.HasYellow);
        Assert.All(drawing.Pixels, p => Assert.Equal(Ink.Red, p));

        byte[] payload = ImageEncoder.EncodeDrawing(drawing, tagA);
        Assert.All(payload.AsSpan(tagA.PlaneBytes).ToArray(), b => Assert.Equal(0xFF, b));
    }

    [Fact]
    public void ABlackWhiteYellowPickSmartTagTakesYellowInItsColourPlane()
    {
        var bwy = new TagProfile("test BWY", 8, 8, 0, false, false, ColorMode.BlackWhiteYellow, PayloadFormat.Planes, 8);
        var drawing = new TagBitmap(8, 8);
        drawing[0, 0] = Ink.Red;
        drawing = drawing.ForColors(bwy.HasRed, bwy.HasYellow);
        Assert.Equal(Ink.Yellow, drawing[0, 0]);

        byte[] payload = ImageEncoder.EncodeDrawing(drawing, bwy);
        Assert.Equal(0x80, payload[bwy.PlaneBytes]);
    }

    [Fact]
    public void InvertLeavesBothColours()
    {
        var image = RgbaImage.Filled(3, 1, Rgb.White);
        image.SetPixel(0, 0, Rgb.Yellow);
        image.SetPixel(1, 0, Rgb.Red);
        var bmp = new TagBitmap(3, 1);

        ImageRenderer.Draw(bmp, 0, 0, 3, 1, image, new ImageStyle(Dither: false, Invert: true), tagHasRed: true, tagHasYellow: true);

        Assert.Equal([Ink.Yellow, Ink.Red, Ink.Black], bmp.Pixels);
    }
}
