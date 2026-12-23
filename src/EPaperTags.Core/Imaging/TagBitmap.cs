namespace EPaperTags.Core.Imaging;

/// <summary>
/// The colours an e-paper tag shows (docs/design.md §4): black and white, and red, yellow or both. The values are the
/// C++ library's too.
/// </summary>
public enum Ink : byte
{
    White = 0,
    Black = 1,
    Red = 2,
    Yellow = 3,
}

/// <summary>
/// A tag image: one <see cref="Ink"/> per pixel, row by row. The renderer draws into it; the encoder packs it.
/// Reads outside the bitmap return white and writes outside it are ignored, so drawing code can clip by itself.
/// </summary>
public sealed class TagBitmap
{
    public int Width { get; }
    public int Height { get; }
    public Ink[] Pixels { get; }

    public TagBitmap(int width, int height, Ink fill = Ink.White)
    {
        if (width <= 0 || height <= 0)
        {
            throw new ArgumentOutOfRangeException(nameof(width), "Width and height must be positive.");
        }

        Width = width;
        Height = height;
        Pixels = new Ink[checked(width * height)];
        if (fill != Ink.White)
        {
            Array.Fill(Pixels, fill);
        }
    }

    private TagBitmap(int width, int height, Ink[] pixels)
    {
        Width = width;
        Height = height;
        Pixels = pixels;
    }

    public Ink this[int x, int y]
    {
        get => (uint)x < (uint)Width && (uint)y < (uint)Height ? Pixels[y * Width + x] : Ink.White;
        set
        {
            if ((uint)x < (uint)Width && (uint)y < (uint)Height)
            {
                Pixels[y * Width + x] = value;
            }
        }
    }

    public TagBitmap Clone() => new(Width, Height, (Ink[])Pixels.Clone());

    public void Fill(Ink ink) => Array.Fill(Pixels, ink);

    /// <summary>How many pixels have this ink (tests and statistics).</summary>
    public int Count(Ink ink) => Pixels.Count(p => p == ink);

    /// <summary>Pure white, black, red and yellow pixels, as the encoder and the PNG export expect.</summary>
    public RgbaImage ToRgba()
    {
        var image = new RgbaImage(Width, Height);
        for (int i = 0; i < Pixels.Length; i++)
        {
            var c = Pixels[i] switch
            {
                Ink.Black => Rgb.Black,
                Ink.Red => Rgb.Red,
                Ink.Yellow => Rgb.Yellow,
                _ => Rgb.White,
            };
            image.Pixels[i * 4] = c.R;
            image.Pixels[i * 4 + 1] = c.G;
            image.Pixels[i * 4 + 2] = c.B;
            image.Pixels[i * 4 + 3] = 255;
        }

        return image;
    }

    /// <summary>
    /// Reads an image that is already reduced to the four colours (or close to them) with the encoder's rules:
    /// red when R &gt; 170 and G &lt; 170, yellow when R &gt; 170, G &gt; 170 and B &lt; 128, else white when the
    /// luminance is above 128, else black.
    /// </summary>
    public static TagBitmap FromRgba(RgbaImage image)
    {
        var bitmap = new TagBitmap(image.Width, image.Height);
        for (int i = 0; i < bitmap.Pixels.Length; i++)
        {
            var c = new Rgb(image.Pixels[i * 4], image.Pixels[i * 4 + 1], image.Pixels[i * 4 + 2]);
            bitmap.Pixels[i] = BwrQuantizer.IsRed(c) ? Ink.Red
                : BwrQuantizer.IsYellow(c) ? Ink.Yellow
                : BwrQuantizer.Luminance(c) > 128 ? Ink.White : Ink.Black;
        }

        return bitmap;
    }

    /// <summary>
    /// The ink a tag with these colours shows for <paramref name="ink"/> (docs/design.md §6.1): a colour the tag lacks
    /// becomes its other colour (yellow → red, red → yellow), else black.
    /// </summary>
    public static Ink Fit(Ink ink, bool hasRed, bool hasYellow) => ink switch
    {
        Ink.Red when !hasRed => hasYellow ? Ink.Yellow : Ink.Black,
        Ink.Yellow when !hasYellow => hasRed ? Ink.Red : Ink.Black,
        _ => ink,
    };

    /// <summary>What a tag with these colours can show (<see cref="Fit"/> on every pixel); the same bitmap when nothing changes.</summary>
    public TagBitmap ForColors(bool hasRed, bool hasYellow)
    {
        if (hasRed && hasYellow)
        {
            return this;
        }

        var copy = Clone();
        for (int i = 0; i < copy.Pixels.Length; i++)
        {
            copy.Pixels[i] = Fit(copy.Pixels[i], hasRed, hasYellow);
        }

        return copy;
    }

    /// <summary>Red and yellow become black: what a black-and-white tag can show.</summary>
    public TagBitmap WithoutRed() => ForColors(false, false);

    /// <summary>A copy with every pixel of one ink changed to another.</summary>
    public TagBitmap Replaced(Ink from, Ink to)
    {
        var copy = Clone();
        for (int i = 0; i < copy.Pixels.Length; i++)
        {
            if (copy.Pixels[i] == from)
            {
                copy.Pixels[i] = to;
            }
        }

        return copy;
    }

    /// <summary>Rotates by 180° (the registry's <c>invert</c>).</summary>
    public TagBitmap Rotated180()
    {
        var result = new TagBitmap(Width, Height);
        for (int i = 0; i < Pixels.Length; i++)
        {
            result.Pixels[Pixels.Length - 1 - i] = Pixels[i];
        }

        return result;
    }

    /// <summary>Moves the content dy rows down (negative: up); the rows that empty become white.</summary>
    public TagBitmap ShiftedRows(int dy)
    {
        var result = new TagBitmap(Width, Height);
        for (int y = 0; y < Height; y++)
        {
            int from = y - dy;
            if (from >= 0 && from < Height)
            {
                Array.Copy(Pixels, from * Width, result.Pixels, y * Width, Width);
            }
        }

        return result;
    }
}
