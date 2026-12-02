using EPaperTags.Core.Rendering;

namespace EPaperTags.Core.Imaging;

/// <summary>
/// How a picture is kept inside a design (docs/design.md §5): as PNG, at most <see cref="MaxSide"/> pixels a side,
/// opaque (alpha laid over white). Only PNG decodes to the same pixels in C# and C++, so programs that put a picture
/// in a design store it this way.
/// </summary>
public static class PictureFile
{
    public const int MaxSide = 1024;

    /// <summary>True when the file can go into a design as it is: a PNG no larger than <see cref="MaxSide"/>.</summary>
    public static bool IsDesignReady(byte[] file, RgbaImage decoded) =>
        PngCodec.IsPng(file) && decoded.Width <= MaxSide && decoded.Height <= MaxSide;

    /// <summary>The picture as a design keeps it: opaque, scaled down by area average when larger, PNG.</summary>
    public static byte[] ToDesignPng(RgbaImage image)
    {
        int w = image.Width, h = image.Height;
        double scale = Math.Min(1.0, MaxSide / (double)Math.Max(w, h));
        int dw = Math.Max(1, (int)Math.Floor(w * scale + 0.5)), dh = Math.Max(1, (int)Math.Floor(h * scale + 0.5));

        var r = new double[w * h];
        var g = new double[w * h];
        var b = new double[w * h];
        var px = image.Pixels;
        for (int i = 0; i < w * h; i++)
        {
            int a = px[i * 4 + 3];
            r[i] = (px[i * 4] * a + 255 * (255 - a)) / 255.0;
            g[i] = (px[i * 4 + 1] * a + 255 * (255 - a)) / 255.0;
            b[i] = (px[i * 4 + 2] * a + 255 * (255 - a)) / 255.0;
        }

        if (dw != w || dh != h)
        {
            r = ImageRenderer.Resample(r, w, h, dw, dh);
            g = ImageRenderer.Resample(g, w, h, dw, dh);
            b = ImageRenderer.Resample(b, w, h, dw, dh);
        }

        var outImage = new RgbaImage(dw, dh);
        var o = outImage.Pixels;
        for (int i = 0; i < dw * dh; i++)
        {
            o[i * 4] = Byte(r[i]);
            o[i * 4 + 1] = Byte(g[i]);
            o[i * 4 + 2] = Byte(b[i]);
            o[i * 4 + 3] = 255;
        }

        return PngCodec.Encode(outImage);
    }

    private static byte Byte(double v) => (byte)Math.Clamp((int)Math.Floor(v + 0.5), 0, 255);
}
