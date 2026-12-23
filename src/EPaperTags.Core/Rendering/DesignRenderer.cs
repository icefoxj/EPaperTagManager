using EPaperTags.Core.Codec;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;

namespace EPaperTags.Core.Rendering;

/// <summary>Options for drawing a design.</summary>
public sealed record RenderOptions
{
    /// <summary>False for a tag without red: red draws yellow (on a black-white-yellow tag) or black, and images get no red.</summary>
    public bool Red { get; init; } = true;

    /// <summary>False for a tag without yellow: yellow draws red (or black) and images get no yellow.</summary>
    public bool Yellow { get; init; } = true;

    /// <summary>The colours of a tag.</summary>
    public static RenderOptions For(TagProfile profile) => new() { Red = profile.HasRed, Yellow = profile.HasYellow };

    /// <summary>Decodes image elements; null: PNG only (<see cref="PngCodec"/>).</summary>
    public IImageDecoder? Decoder { get; init; }

    /// <summary>Gets the warnings (an image that could not be decoded...).</summary>
    public Action<string>? Warn { get; init; }
}

/// <summary>Draws a design into a <see cref="TagBitmap"/> by the rules of docs/design.md §6.</summary>
public static class DesignRenderer
{
    public static TagBitmap Render(Design d, IReadOnlyDictionary<string, string>? values = null, RenderOptions? options = null)
    {
        options ??= new RenderOptions();
        var canvas = new Canvas(d.Width, d.Height, d.Background.ToInk() ?? Ink.White, options.Red, options.Yellow);
        foreach (var e in d.Elements)
        {
            Draw(canvas, e, d, values, options);
        }

        return canvas.Bitmap;
    }

    /// <summary>
    /// The design at the profile's drawing size W × H: a design of W × V (V the visible rows) or W × H is drawn as it
    /// is, any other size is first scaled to W × V; rows below the design stay white.
    /// </summary>
    public static TagBitmap RenderForProfile(Design d, TagProfile profile, IReadOnlyDictionary<string, string>? values = null,
        IImageDecoder? decoder = null, Action<string>? warn = null)
    {
        int w = profile.Width, h = profile.Height, v = profile.VisibleHeight;
        var design = (d.Width == w && (d.Height == v || d.Height == h)) ? d : d.ScaleTo(w, v);
        var drawn = Render(design, values, RenderOptions.For(profile) with { Decoder = decoder, Warn = warn });
        if (drawn.Width == w && drawn.Height == h)
        {
            return drawn;
        }

        var full = new TagBitmap(w, h);
        for (int j = 0; j < Math.Min(h, drawn.Height); j++)
        {
            Array.Copy(drawn.Pixels, j * drawn.Width, full.Pixels, j * w, Math.Min(w, drawn.Width));
        }

        return full;
    }

    /// <summary>One element, its placeholders and showIf resolved against the design.</summary>
    public static void Draw(Canvas canvas, Element e, Design d, IReadOnlyDictionary<string, string>? values, RenderOptions options)
    {
        if (!d.IsShown(e, values))
        {
            return;
        }

        switch (e)
        {
            case RectElement r:
                canvas.Rect(r.X, r.Y, r.W, r.H, r.Fill, r.Stroke, r.StrokeWidth, r.Cut);
                break;
            case EllipseElement el:
                canvas.Ellipse(el.X, el.Y, el.W, el.H, el.Fill, el.Stroke, el.StrokeWidth);
                break;
            case LineElement l:
                canvas.Line(l.X1, l.Y1, l.X2, l.Y2, l.Stroke, l.StrokeWidth);
                break;
            case TextElement t:
                canvas.TextBox(t.X, t.Y, t.W, t.H, d.Substitute(t.Text, values),
                    new TextStyle(t.Font, t.Bold, t.Size, t.Align, t.VAlign, t.Wrap, t.Fit, t.LineSpacing), t.Color);
                break;
            case BarElement b:
                canvas.Bar(b.X, b.Y, b.W, b.H, Design.ParseNumber(d.Substitute(b.Value, values)), b.Max, b.Fill, b.Stroke,
                    b.StrokeWidth);
                break;
            case ImageElement im:
                DrawImage(canvas, im, options);
                break;
            case BitmapElement bm:
                DrawBitmap(canvas, bm);
                break;
        }
    }

    private static void DrawImage(Canvas canvas, ImageElement im, RenderOptions options)
    {
        if (im.Source.Length == 0)
        {
            return;
        }

        RgbaImage? img = null;
        try
        {
            img = (options.Decoder ?? PngCodec.Instance).Decode(im.Source);
            if (img is null && options.Decoder is not null && PngCodec.IsPng(im.Source))
            {
                img = PngCodec.Decode(im.Source);
            }
        }
        catch (Exception ex) when (ex is InvalidDataException or NotSupportedException or IOException)
        {
            options.Warn?.Invoke($"Image {im.Id}: {ex.Message}");
        }

        if (img is null)
        {
            options.Warn?.Invoke($"Image {im.Id}: the file could not be decoded; skipped.");
            return;
        }

        canvas.Image(im.X, im.Y, im.W, im.H, img,
            new ImageStyle(im.Fit, im.Dither, im.Threshold, im.Red, im.Invert, im.Brightness, im.Contrast, im.Yellow));
    }

    private static void DrawBitmap(Canvas canvas, BitmapElement bm)
    {
        for (int j = 0; j < bm.H; j++)
        {
            for (int i = 0; i < bm.W; i++)
            {
                switch (bm[i, j])
                {
                    case BitmapElement.White:
                        canvas.Pixel(bm.X + i, bm.Y + j, Paint.White);
                        break;
                    case BitmapElement.Black:
                        canvas.Pixel(bm.X + i, bm.Y + j, Paint.Black);
                        break;
                    case BitmapElement.Red:
                        canvas.Pixel(bm.X + i, bm.Y + j, Paint.Red);
                        break;
                    case BitmapElement.Yellow:
                        canvas.Pixel(bm.X + i, bm.Y + j, Paint.Yellow);
                        break;
                }
            }
        }
    }
}
