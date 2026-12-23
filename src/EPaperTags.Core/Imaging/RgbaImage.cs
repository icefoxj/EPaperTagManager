namespace EPaperTags.Core.Imaging;

/// <summary>An opaque colour.</summary>
public readonly record struct Rgb(byte R, byte G, byte B)
{
    public static readonly Rgb Black = new(0, 0, 0);
    public static readonly Rgb White = new(255, 255, 255);
    public static readonly Rgb Red = new(255, 0, 0);
    public static readonly Rgb Yellow = new(255, 255, 0);
}

/// <summary>
/// A plain in-memory image: 4 bytes per pixel (R, G, B, A), row by row, left to right and top to bottom. It is the
/// order of an HTML canvas's ImageData, which makes comparisons with atc1441's code easy.
/// </summary>
public sealed class RgbaImage
{
    public int Width { get; }
    public int Height { get; }
    public byte[] Pixels { get; }

    public RgbaImage(int width, int height)
        : this(width, height, new byte[checked(width * height * 4)])
    {
    }

    public RgbaImage(int width, int height, byte[] pixels)
    {
        if (width <= 0 || height <= 0)
        {
            throw new ArgumentOutOfRangeException(nameof(width), "Width and height must be positive.");
        }

        if (pixels.Length != width * height * 4)
        {
            throw new ArgumentException(
                $"Expected {width * height * 4} bytes for {width}×{height}, got {pixels.Length}.", nameof(pixels));
        }

        Width = width;
        Height = height;
        Pixels = pixels;
    }

    /// <summary>An image of one colour.</summary>
    public static RgbaImage Filled(int width, int height, Rgb color)
    {
        var image = new RgbaImage(width, height);
        for (int i = 0; i < width * height; i++)
        {
            image.Pixels[i * 4] = color.R;
            image.Pixels[i * 4 + 1] = color.G;
            image.Pixels[i * 4 + 2] = color.B;
            image.Pixels[i * 4 + 3] = 255;
        }

        return image;
    }

    public Rgb GetPixel(int x, int y)
    {
        int i = IndexOf(x, y);
        return new Rgb(Pixels[i], Pixels[i + 1], Pixels[i + 2]);
    }

    public void SetPixel(int x, int y, Rgb color)
    {
        int i = IndexOf(x, y);
        Pixels[i] = color.R;
        Pixels[i + 1] = color.G;
        Pixels[i + 2] = color.B;
        Pixels[i + 3] = 255;
    }

    public RgbaImage Clone() => new(Width, Height, (byte[])Pixels.Clone());

    private int IndexOf(int x, int y)
    {
        if ((uint)x >= (uint)Width || (uint)y >= (uint)Height)
        {
            throw new ArgumentOutOfRangeException(nameof(x), $"Pixel ({x}, {y}) is outside the {Width}×{Height} image.");
        }

        return (y * Width + x) * 4;
    }
}
