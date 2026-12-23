using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;

namespace EPaperTags.Core.Rendering;

/// <summary>How a picture is fitted and reduced to the tag's inks (docs/design.md §6.6).</summary>
public sealed record ImageStyle(
    ImageFit Fit = ImageFit.Contain,
    bool Dither = true,
    int Threshold = 128,
    bool Red = true,
    bool Invert = false,
    int Brightness = 0,
    int Contrast = 0,
    bool Yellow = true);

/// <summary>The image element's pipeline, step by step as in docs/design.md §6.6 and §6.10.</summary>
public static class ImageRenderer
{
    /// <summary>
    /// Draws a picture fitted in the box (x, y, w, h), clipped to the box and the canvas. <paramref name="tagHasRed"/>
    /// false: no pixel is decided as red; <paramref name="tagHasYellow"/> false: none as yellow.
    /// </summary>
    public static void Draw(TagBitmap bmp, int x, int y, int w, int h, RgbaImage img, ImageStyle st, bool tagHasRed,
        bool tagHasYellow = false)
    {
        if (w <= 0 || h <= 0 || img.Width <= 0 || img.Height <= 0)
        {
            return;
        }

        int iw = img.Width, ih = img.Height;

        // 1-2. Over white with the alpha, then brightness and contrast (doubles, not rounded).
        var r = new double[iw * ih];
        var g = new double[iw * ih];
        var b = new double[iw * ih];
        double gain = 1 + st.Contrast / 100.0;
        double lift = st.Brightness * 1.28;
        for (int i = 0; i < iw * ih; i++)
        {
            int alpha = img.Pixels[i * 4 + 3];
            r[i] = Adjust((img.Pixels[i * 4] * alpha + 255 * (255 - alpha)) / 255.0, gain, lift);
            g[i] = Adjust((img.Pixels[i * 4 + 1] * alpha + 255 * (255 - alpha)) / 255.0, gain, lift);
            b[i] = Adjust((img.Pixels[i * 4 + 2] * alpha + 255 * (255 - alpha)) / 255.0, gain, lift);
        }

        // 3. Target size and place.
        int dw, dh, px, py;
        if (st.Fit == ImageFit.Stretch)
        {
            dw = w;
            dh = h;
            px = x;
            py = y;
        }
        else
        {
            double sw = (double)w / iw, sh = (double)h / ih;
            double s = st.Fit == ImageFit.Cover ? Math.Max(sw, sh) : Math.Min(sw, sh);
            dw = Math.Max(1, (int)Math.Floor(iw * s + 0.5));
            dh = Math.Max(1, (int)Math.Floor(ih * s + 0.5));
            px = x + (int)Math.Floor((w - dw) / 2.0);
            py = y + (int)Math.Floor((h - dh) / 2.0);
        }

        // 4. Area average.
        var rr = Resample(r, iw, ih, dw, dh);
        var gg = Resample(g, iw, ih, dw, dh);
        var bb = Resample(b, iw, ih, dw, dh);

        // 5. Quantize.
        int n = dw * dh;
        var gray = new double[n];
        var accent = new Ink[n];
        bool allowRed = st.Red && tagHasRed;
        bool allowYellow = st.Yellow && tagHasYellow;
        for (int i = 0; i < n; i++)
        {
            accent[i] = allowRed && rr[i] > 170 && gg[i] < 170 ? Ink.Red
                : allowYellow && rr[i] > 170 && gg[i] > 170 && bb[i] < 128 ? Ink.Yellow
                : Ink.White;
            gray[i] = 0.2126 * rr[i] + 0.7152 * gg[i] + 0.0722 * bb[i];
        }

        var inks = new Ink[n];
        BwrQuantizer.Diffuse(gray, accent, dw, dh, st.Threshold, st.Dither, inks);

        // 6-7. Invert, then draw clipped to the box and the canvas.
        int cx0 = Math.Max(Math.Max(0, x), px), cy0 = Math.Max(Math.Max(0, y), py);
        int cx1 = Math.Min(Math.Min(bmp.Width, x + w), px + dw), cy1 = Math.Min(Math.Min(bmp.Height, y + h), py + dh);
        for (int j = cy0; j < cy1; j++)
        {
            for (int i = cx0; i < cx1; i++)
            {
                var ink = inks[(j - py) * dw + (i - px)];
                if (st.Invert && ink is Ink.White or Ink.Black)
                {
                    ink = ink == Ink.White ? Ink.Black : Ink.White;
                }

                bmp.Pixels[j * bmp.Width + i] = ink;
            }
        }
    }

    private static double Adjust(double v, double gain, double lift)
    {
        v = (v - 128) * gain + 128 + lift;
        return v < 0 ? 0 : v > 255 ? 255 : v;
    }

    /// <summary>Area-average resampling of one channel (rows outer, columns inner).</summary>
    public static double[] Resample(double[] src, int iw, int ih, int dw, int dh)
    {
        var dst = new double[dw * dh];
        for (int j = 0; j < dh; j++)
        {
            double sy0 = (double)(j * ih) / dh, sy1 = (double)((j + 1) * ih) / dh;
            int ya = (int)Math.Floor(sy0), yb = (int)Math.Ceiling(sy1) - 1;
            for (int i = 0; i < dw; i++)
            {
                double sx0 = (double)(i * iw) / dw, sx1 = (double)((i + 1) * iw) / dw;
                int xa = (int)Math.Floor(sx0), xb = (int)Math.Ceiling(sx1) - 1;
                double sum = 0;
                for (int sy = ya; sy <= yb; sy++)
                {
                    double oy = Math.Min(sy1, sy + 1) - Math.Max(sy0, sy);
                    for (int sx = xa; sx <= xb; sx++)
                    {
                        double ox = Math.Min(sx1, sx + 1) - Math.Max(sx0, sx);
                        sum += ox * oy * src[sy * iw + sx];
                    }
                }

                dst[j * dw + i] = sum / ((sx1 - sx0) * (sy1 - sy0));
            }
        }

        return dst;
    }
}
