using EPaperTags.Core.Codec;
using EPaperTags.Core.Rendering;

namespace EPaperTags.Core.Designs;

/// <summary>
/// Designs made in code: the test pattern (docs/design.md §6.9), the quick text card of <c>--text</c> and a picture
/// filling the tag. The C++ library builds the same ones.
/// </summary>
public static class QuickDesigns
{
    /// <summary>
    /// Frame, rulers, TOP, an arrow up, a red block (and a yellow one left of it on a tag with yellow) and the size:
    /// checks rotation, mirroring and the colours.
    /// </summary>
    public static Design TestPattern(TagProfile profile)
    {
        int w = profile.Width, h = profile.Height, v = profile.VisibleHeight;
        var d = new Design(w, h) { Name = "Test pattern" };
        var e = d.Elements;
        e.Add(new RectElement { X = 0, Y = 0, W = w, H = h, Fill = Paint.None, Stroke = Paint.Black, StrokeWidth = 1 });
        for (int x = 0; x < w; x += 8)
        {
            int len = x % 32 == 0 ? 8 : 4;
            e.Add(Line(x, 0, x, len - 1, 1));
            e.Add(Line(x, h - 1, x, h - len, 1));
        }

        for (int y = 0; y < h; y += 8)
        {
            int len = y % 32 == 0 ? 8 : 4;
            e.Add(Line(0, y, len - 1, y, 1));
            e.Add(Line(w - 1, y, w - len, y, 1));
        }

        if (v < h)
        {
            for (int x = 0; x < w; x += 8)
            {
                e.Add(Line(x, v - 1, x + 3, v - 1, 1));
            }
        }

        e.Add(new TextElement { X = 12, Y = 8, W = 120, H = 30, Text = "TOP", Font = FontFace.Sans, Bold = true, Size = 28 });
        int cx = w / 2;
        e.Add(Line(cx, 30, cx, v - 12, 4));
        e.Add(Line(cx, 12, cx - 12, 26, 4));
        e.Add(Line(cx, 12, cx + 12, 26, 4));
        e.Add(new RectElement { X = w - 60, Y = v - 40, W = 48, H = 28, Fill = Paint.Red, Stroke = Paint.None });
        if (profile.HasYellow)
        {
            e.Add(new RectElement { X = w - 112, Y = v - 40, W = 48, H = 28, Fill = Paint.Yellow, Stroke = Paint.None });
        }

        e.Add(new TextElement { X = 12, Y = v - 28, W = 120, H = 16, Text = $"{w}×{h}", Font = FontFace.Sans, Size = 14 });
        return d;
    }

    private static LineElement Line(int x1, int y1, int x2, int y2, int width) =>
        new() { X1 = x1, Y1 = y1, X2 = x2, Y2 = y2, Stroke = Paint.Black, StrokeWidth = width };

    /// <summary>
    /// The quick text card (<c>--text "L1|!L2"</c>): one centred line per <c>|</c>, <c>!</c> at the start = red, all
    /// at the largest common size (sans bold) that fits the visible area with a 4 px margin.
    /// </summary>
    public static Design Text(string lines, TagProfile profile)
    {
        int w = profile.Width, v = profile.VisibleHeight;
        var d = new Design(w, profile.Height) { Name = "Text" };
        var parts = lines.Split('|');
        int n = parts.Length;
        int row = (v - 8) / n;
        var texts = new string[n];
        var red = new bool[n];
        for (int k = 0; k < n; k++)
        {
            red[k] = parts[k].StartsWith('!');
            texts[k] = red[k] ? parts[k][1..] : parts[k];
        }

        int size = Math.Max(TextRenderer.MinFitSize, (int)Math.Floor(row / 1.2));
        while (size > TextRenderer.MinFitSize && texts.Any(t => TextRenderer.MeasureLine(t, FontFace.Sans, true, size) > w - 8))
        {
            size--;
        }

        for (int k = 0; k < n; k++)
        {
            d.Elements.Add(new TextElement
            {
                X = 4, Y = 4 + k * row, W = w - 8, H = row, Text = texts[k], Font = FontFace.Sans, Bold = true, Size = size,
                Color = red[k] ? Paint.Red : Paint.Black, Align = HAlign.Center, VAlign = VAlign.Middle,
            });
        }

        return d;
    }

    /// <summary>A picture fitted to the visible area as one image element (threshold 128, red on).</summary>
    public static Design Image(byte[] file, TagProfile profile, bool dither)
    {
        var d = new Design(profile.Width, profile.Height) { Name = "Image" };
        d.Elements.Add(new ImageElement
        {
            X = 0, Y = 0, W = profile.Width, H = profile.VisibleHeight, Source = file, Fit = ImageFit.Contain, Dither = dither,
        });
        return d;
    }
}

/// <summary>The built-in templates (<c>templates/*.eptag</c>, embedded), drawn for 296 × 128.</summary>
public static class Templates
{
    public static readonly string[] Names = ["message", "badge", "price", "shelf", "status"];

    public static Design Load(string name)
    {
        using var s = typeof(Templates).Assembly.GetManifestResourceStream($"templates/{name}.eptag")
                      ?? throw new ArgumentException($"There is no template \"{name}\".", nameof(name));
        using var reader = new StreamReader(s);
        return DesignJson.Parse(reader.ReadToEnd());
    }
}
