namespace EPaperTags.Core.Imaging;

/// <summary>Reduces an image to black, white and the colours the tag has (red, yellow).</summary>
public static class BwrQuantizer
{
    /// <summary>
    /// The rules of atc1441's <c>getPixelData</c>: a pixel is "white" when its luminance is above 128 and "red" when
    /// R &gt; 170 and G &lt; 170.
    /// </summary>
    public static double Luminance(Rgb c) => 0.2126 * c.R + 0.7152 * c.G + 0.0722 * c.B;

    public static bool IsRed(Rgb c) => c.R > 170 && c.G < 170;

    /// <summary>Yellow, on a tag that has it (docs/design.md §6.6): R &gt; 170, G &gt; 170 and B &lt; 128.</summary>
    public static bool IsYellow(Rgb c) => c.R > 170 && c.G > 170 && c.B < 128;

    /// <summary>Returns an image with only the pure colours the tag can show.</summary>
    /// <param name="allowRed">False on tags without red.</param>
    /// <param name="dither">
    /// True for Floyd-Steinberg on the greys. Red and yellow are always decided by the threshold, without error
    /// diffusion, so that greys do not get sprinkled with coloured dots (the same idea as gicisky-tag's "combined"
    /// mode).
    /// </param>
    /// <param name="allowYellow">True on tags with yellow.</param>
    public static RgbaImage Quantize(RgbaImage source, bool allowRed, bool dither, bool allowYellow = false) =>
        Reduce(source, allowRed, dither, allowYellow).ToRgba();

    /// <summary>The same as <see cref="Quantize"/>, returning inks.</summary>
    public static TagBitmap Reduce(RgbaImage source, bool allowRed, bool dither, bool allowYellow = false)
    {
        int w = source.Width;
        int h = source.Height;
        var result = new TagBitmap(w, h);

        // Luminance of each pixel as a double, so the dithering error can accumulate.
        var gray = new double[w * h];
        var accent = new Ink[w * h];
        for (int i = 0; i < w * h; i++)
        {
            var c = new Rgb(source.Pixels[i * 4], source.Pixels[i * 4 + 1], source.Pixels[i * 4 + 2]);
            gray[i] = Luminance(c);
            accent[i] = allowRed && IsRed(c) ? Ink.Red : allowYellow && IsYellow(c) ? Ink.Yellow : Ink.White;
        }

        Diffuse(gray, accent, w, h, 128, dither, result.Pixels);
        return result;
    }

    /// <summary>
    /// The shared core of the quantizer and the design renderer's image element (docs/design.md §6.6 step 5):
    /// a pixel whose <paramref name="accent"/> is red or yellow takes that colour; the others (accent white) are white
    /// above <paramref name="threshold"/>, with Floyd-Steinberg spreading the error to neighbours that are not
    /// coloured when <paramref name="dither"/> is on.
    /// </summary>
    public static void Diffuse(double[] gray, Ink[] accent, int w, int h, double threshold, bool dither, Ink[] output)
    {
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                int i = y * w + x;
                if (accent[i] != Ink.White)
                {
                    output[i] = accent[i];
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
                Spread(gray, accent, w, h, x + 1, y, error * 7 / 16);
                Spread(gray, accent, w, h, x - 1, y + 1, error * 3 / 16);
                Spread(gray, accent, w, h, x, y + 1, error * 5 / 16);
                Spread(gray, accent, w, h, x + 1, y + 1, error * 1 / 16);
            }
        }
    }

    private static void Spread(double[] gray, Ink[] accent, int w, int h, int x, int y, double amount)
    {
        if (x < 0 || x >= w || y >= h)
        {
            return;
        }

        int i = y * w + x;
        if (accent[i] == Ink.White)
        {
            gray[i] += amount;
        }
    }
}
