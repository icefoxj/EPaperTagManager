using EPaperTags.Core.Codec;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;

namespace EPaperTags.Core.Rendering;

/// <summary>
/// Drawing from code by the rules of docs/design.md §6 (the C++ library's <c>Canvas</c> has the same calls): for
/// programs that make a tag image without a design file. A colour the canvas lacks is drawn in its other colour, else
/// black (<see cref="TagBitmap.Fit"/>).
/// </summary>
public sealed class Canvas
{
    public TagBitmap Bitmap { get; }

    /// <summary>False on a tag without red: red paints yellow (on a black-white-yellow tag) or black, and images get no red.</summary>
    public bool HasRed { get; }

    /// <summary>False on a tag without yellow: yellow paints red (or black) and images get no yellow.</summary>
    public bool HasYellow { get; }

    public int Width => Bitmap.Width;
    public int Height => Bitmap.Height;

    /// <summary>A canvas with the colours given: all four by default. A black-and-white tag needs both flags false.</summary>
    public Canvas(int width, int height, Ink background = Ink.White, bool hasRed = true, bool hasYellow = true)
    {
        HasRed = hasRed;
        HasYellow = hasYellow;
        Bitmap = new TagBitmap(width, height, Map(background));
    }

    /// <summary>A canvas of the profile's drawing size and colours.</summary>
    public Canvas(TagProfile profile, Ink background = Ink.White)
        : this(profile.Width, profile.Height, background, profile.HasRed, profile.HasYellow)
    {
    }

    public Canvas(TagBitmap bitmap, bool hasRed = true, bool hasYellow = true)
    {
        Bitmap = bitmap;
        HasRed = hasRed;
        HasYellow = hasYellow;
    }

    private Ink Map(Ink ink) => TagBitmap.Fit(ink, HasRed, HasYellow);

    private Ink? InkOf(Paint p) => p.ToInk() is { } i ? Map(i) : null;

    public void Clear(Ink ink) => Bitmap.Fill(Map(ink));

    public void Pixel(int x, int y, Paint p)
    {
        if (InkOf(p) is { } i)
        {
            Bitmap[x, y] = i;
        }
    }

    public void Rect(int x, int y, int w, int h, Paint fill, Paint stroke = Paint.None, int strokeWidth = 1, int cut = 0) =>
        Raster.Rect(Bitmap, x, y, w, h, InkOf(fill), InkOf(stroke), strokeWidth, cut);

    public void Ellipse(int x, int y, int w, int h, Paint fill, Paint stroke = Paint.None, int strokeWidth = 1) =>
        Raster.Ellipse(Bitmap, x, y, w, h, InkOf(fill), InkOf(stroke), strokeWidth);

    public void Line(int x1, int y1, int x2, int y2, Paint stroke = Paint.Black, int width = 1)
    {
        if (InkOf(stroke) is { } i)
        {
            Raster.Line(Bitmap, x1, y1, x2, y2, width, i);
        }
    }

    /// <summary>A line with float end points (no +0.5), as the mech font strokes are drawn.</summary>
    public void LineF(double ax, double ay, double bx, double by, double width, Paint p)
    {
        if (InkOf(p) is { } i)
        {
            Raster.Segment(Bitmap, ax, ay, bx, by, width, i);
        }
    }

    /// <summary>A bar (§6.8): the frame, then <c>round(f × inner width)</c> pixels filled, f = value / max in 0…1.</summary>
    public void Bar(int x, int y, int w, int h, double value, double max, Paint fill = Paint.Black, Paint stroke = Paint.Black,
        int strokeWidth = 1)
    {
        int s = stroke == Paint.None ? 0 : Math.Max(0, strokeWidth);
        if (s > 0)
        {
            Raster.Rect(Bitmap, x, y, w, h, null, InkOf(stroke), s, 0);
        }

        double f = max <= 0 ? 0 : Math.Clamp(value / max, 0, 1);
        if (double.IsNaN(f))
        {
            f = 0;
        }

        int filled = (int)Math.Floor(f * (w - 2 * s) + 0.5);
        if (filled > 0 && InkOf(fill) is { } fi)
        {
            Raster.Rect(Bitmap, x + s, y + s, filled, h - 2 * s, fi, null, 0, 0);
        }
    }

    /// <summary>One line of text, its left edge at x and its baseline at <paramref name="baseline"/>.</summary>
    public void Text(double x, double baseline, string text, FontFace face, bool bold, int size, Paint color)
    {
        if (InkOf(color) is { } i)
        {
            TextRenderer.DrawLine(Bitmap, x, baseline, text, face, bold, size, i);
        }
    }

    public static double TextWidth(string text, FontFace face, bool bold, int size) =>
        TextRenderer.MeasureLine(text, face, bold, size);

    /// <summary>A text laid out in a box (§6.5); returns the size used (after fit).</summary>
    public int TextBox(int x, int y, int w, int h, string text, TextStyle style, Paint color)
    {
        int s = TextRenderer.FitSize(text, style, w, h);
        if (InkOf(color) is { } i)
        {
            TextRenderer.DrawBox(Bitmap, x, y, w, h, text, style, i);
        }

        return s;
    }

    /// <summary>A picture fitted in a box (§6.6).</summary>
    public void Image(int x, int y, int w, int h, RgbaImage image, ImageStyle? style = null) =>
        ImageRenderer.Draw(Bitmap, x, y, w, h, image, style ?? new ImageStyle(), HasRed, HasYellow);

    /// <summary>A bitmap 1:1; pixels of <paramref name="transparent"/> are skipped.</summary>
    public void Blit(int x, int y, TagBitmap source, Ink? transparent = null)
    {
        for (int j = 0; j < source.Height; j++)
        {
            for (int i = 0; i < source.Width; i++)
            {
                var ink = source.Pixels[j * source.Width + i];
                if (ink != transparent)
                {
                    Bitmap[x + i, y + j] = Map(ink);
                }
            }
        }
    }
}
