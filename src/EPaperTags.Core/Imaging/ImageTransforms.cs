namespace EPaperTags.Core.Imaging;

/// <summary>Rotations, mirrors and shifts. Every operation returns a new image.</summary>
public static class ImageTransforms
{
    /// <summary>
    /// Rotates counter-clockwise by a multiple of 90°. It is the direction of Pillow's
    /// <c>Image.rotate(degrees, expand=True)</c>, which hass-ble-esl uses in its tag profiles.
    /// </summary>
    public static RgbaImage RotateCounterClockwise(RgbaImage source, int degrees)
    {
        int w = source.Width;
        int h = source.Height;

        return NormalizeDegrees(degrees) switch
        {
            0 => source.Clone(),
            // The top-right corner becomes the top-left corner.
            90 => Remap(source, h, w, (x, y) => (y, w - 1 - x)),
            180 => Remap(source, w, h, (x, y) => (w - 1 - x, h - 1 - y)),
            // 270° counter-clockwise = 90° clockwise.
            270 => Remap(source, h, w, (x, y) => (h - 1 - y, x)),
            _ => throw new ArgumentException($"Only multiples of 90° are supported ({degrees}° requested).", nameof(degrees)),
        };
    }

    /// <summary>Horizontal mirror: the left column goes to the right.</summary>
    public static RgbaImage MirrorHorizontal(RgbaImage source) =>
        Remap(source, source.Width, source.Height, (x, y) => (source.Width - 1 - x, y));

    /// <summary>Vertical mirror: the top row goes to the bottom.</summary>
    public static RgbaImage MirrorVertical(RgbaImage source) =>
        Remap(source, source.Width, source.Height, (x, y) => (x, source.Height - 1 - y));

    /// <summary>
    /// Moves the content <paramref name="dx"/> pixels right and <paramref name="dy"/> down (negative values move the
    /// other way). The space left empty is painted with <paramref name="fill"/>.
    /// </summary>
    public static RgbaImage Shift(RgbaImage source, int dx, int dy, Rgb fill)
    {
        var result = RgbaImage.Filled(source.Width, source.Height, fill);
        for (int y = 0; y < source.Height; y++)
        {
            int ty = y + dy;
            if (ty < 0 || ty >= source.Height)
            {
                continue;
            }

            for (int x = 0; x < source.Width; x++)
            {
                int tx = x + dx;
                if (tx >= 0 && tx < source.Width)
                {
                    result.SetPixel(tx, ty, source.GetPixel(x, y));
                }
            }
        }

        return result;
    }

    private static int NormalizeDegrees(int degrees) => ((degrees % 360) + 360) % 360;

    /// <summary>Copies each source pixel (x, y) to the position the function gives.</summary>
    private static RgbaImage Remap(RgbaImage source, int newWidth, int newHeight, Func<int, int, (int X, int Y)> destinationOf)
    {
        var result = new RgbaImage(newWidth, newHeight);
        for (int y = 0; y < source.Height; y++)
        {
            for (int x = 0; x < source.Width; x++)
            {
                var (dx, dy) = destinationOf(x, y);
                int from = (y * source.Width + x) * 4;
                int to = (dy * newWidth + dx) * 4;
                Array.Copy(source.Pixels, from, result.Pixels, to, 4);
            }
        }

        return result;
    }
}
