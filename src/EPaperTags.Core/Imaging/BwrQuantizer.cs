namespace EPaperTags.Core.Imaging;

/// <summary>Reduces an image to black, white and (when the tag has it) red.</summary>
public static class BwrQuantizer
{
    /// <summary>
    /// The rules of atc1441's <c>getPixelData</c>: a pixel is "white" when its luminance is above 128 and "red" when
    /// R &gt; 170 and G &lt; 170.
    /// </summary>
    public static double Luminance(Rgb c) => 0.2126 * c.R + 0.7152 * c.G + 0.0722 * c.B;

    public static bool IsRed(Rgb c) => c.R > 170 && c.G < 170;

    /// <summary>Returns an image with only the pure colours the tag can show.</summary>
    /// <param name="allowRed">False on black-and-white tags.</param>
    /// <param name="dither">
    /// True for Floyd-Steinberg on the greys. Red is always decided by the threshold, without error diffusion, so
    /// that greys do not get sprinkled with red dots (the same idea as gicisky-tag's "combined" mode).
    /// </param>
    public static RgbaImage Quantize(RgbaImage source, bool allowRed, bool dither) =>
        Reduce(source, allowRed, dither).ToRgba();

    /// <summary>The same as <see cref="Quantize"/>, returning inks.</summary>
    public static TagBitmap Reduce(RgbaImage source, bool allowRed, bool dither)
    {
        int w = source.Width;
        int h = source.Height;
        var result = new TagBitmap(w, h);

        // Luminance of each pixel as a double, so the dithering error can accumulate.
        var gray = new double[w * h];
        var red = new bool[w * h];
        for (int i = 0; i < w * h; i++)
        {
            var c = new Rgb(source.Pixels[i * 4], source.Pixels[i * 4 + 1], source.Pixels[i * 4 + 2]);
            gray[i] = Luminance(c);
            red[i] = allowRed && IsRed(c);
        }

        Diffuse(gray, red, w, h, 128, dither, result.Pixels);
        return result;
    }

    /// <summary>
    /// The shared core of the quantizer and the design renderer's image element (docs/design.md §6.6 step 5):
    /// red pixels are red; the others are white above <paramref name="threshold"/>, with Floyd-Steinberg spreading
    /// the error to neighbours that are not red when <paramref name="dither"/> is on.
    /// </summary>
    public static void Diffuse(double[] gray, bool[] red, int w, int h, double threshold, bool dither, Ink[] output)
    {
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                int i = y * w + x;
                if (red[i])
                {
                    output[i] = Ink.Red;
                    continue;
                }

                bool white = gray[i] > threshold;
                output[i] = white ? Ink.White : Ink.Black;

                if (!dither)
                {
                    continue;
                }

                // Floyd-Steinberg: spread the error over the neighbours not handled yet.
                double error = gray[i] - (white ? 255 : 0);
                Spread(gray, red, w, h, x + 1, y, error * 7 / 16);
                Spread(gray, red, w, h, x - 1, y + 1, error * 3 / 16);
                Spread(gray, red, w, h, x, y + 1, error * 5 / 16);
                Spread(gray, red, w, h, x + 1, y + 1, error * 1 / 16);
            }
        }
    }

    private static void Spread(double[] gray, bool[] red, int w, int h, int x, int y, double amount)
    {
        if (x < 0 || x >= w || y >= h)
        {
            return;
        }

        int i = y * w + x;
        if (!red[i])
        {
            gray[i] += amount;
        }
    }
}
