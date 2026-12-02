using System.Text;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using EPaperTags.Core.Text;

namespace EPaperTags.Core.Rendering;

/// <summary>The embedded fonts: Barlow Semi Condensed (sans) and Chakra Petch (tech), Medium and Bold.</summary>
public static class FontLibrary
{
    private static readonly Lazy<TrueTypeFont>[] Fonts =
    [
        new(() => Load("BarlowSemiCondensed-Medium.ttf")),
        new(() => Load("BarlowSemiCondensed-Bold.ttf")),
        new(() => Load("ChakraPetch-Medium.ttf")),
        new(() => Load("ChakraPetch-Bold.ttf")),
    ];

    /// <summary>The TrueType font of a face; null for the mech stroke font.</summary>
    public static TrueTypeFont? Get(FontFace face, bool bold) => face switch
    {
        FontFace.Sans => Fonts[bold ? 1 : 0].Value,
        FontFace.Tech => Fonts[bold ? 3 : 2].Value,
        _ => null,
    };

    private static TrueTypeFont Load(string file)
    {
        using var s = typeof(FontLibrary).Assembly.GetManifestResourceStream("fonts/" + file)
                      ?? throw new InvalidOperationException($"The font {file} is not embedded.");
        using var ms = new MemoryStream();
        s.CopyTo(ms);
        return TrueTypeFont.Load(ms.ToArray(), file);
    }
}

/// <summary>How a text box is laid out (docs/design.md §6.5).</summary>
public sealed record TextStyle(
    FontFace Face = FontFace.Sans,
    bool Bold = false,
    int Size = 16,
    HAlign Align = HAlign.Left,
    VAlign VAlign = VAlign.Top,
    bool Wrap = false,
    bool Fit = false,
    double LineSpacing = 1.0);

/// <summary>Text by the rules of docs/design.md §6.5 and §6.10, the same as the C++ library's.</summary>
public static class TextRenderer
{
    public const int MinFitSize = 6;

    // ---------------------------------------------------------------- measuring

    /// <summary>A line's width in pixels: the sum of the advances (TTF), or the mech advances minus the last weight.</summary>
    public static double MeasureLine(string line, FontFace face, bool bold, int size)
    {
        var font = FontLibrary.Get(face, bold);
        if (font is not null)
        {
            double k = (double)size / font.UnitsPerEm;
            double width = 0;
            foreach (var r in line.EnumerateRunes())
            {
                width += font.AdvanceWidth(font.GlyphIndex(r.Value)) * k;
            }

            return width;
        }

        var (_, wt, u, _) = MechMetrics(size, bold);
        double mw = 0;
        bool any = false;
        foreach (var r in line.EnumerateRunes())
        {
            mw += MechGlyphs.Find(r.Value).Cols * u + wt + wt;
            any = true;
        }

        return any ? mw - wt : 0;
    }

    private static (double C, int Wt, double U, double H) MechMetrics(int size, bool bold)
    {
        double c = 0.7 * size;
        int wt = bold ? Math.Max(2, (int)Math.Floor(size * 0.14 + 0.5)) : Math.Max(1, (int)Math.Floor(size * 0.09 + 0.5));
        double u = (c - wt) / 6;
        double h = wt / 2.0;
        return (c, wt, u, h);
    }

    // ---------------------------------------------------------------- one line

    /// <summary>Draws one line with its left edge at <paramref name="x"/> and its baseline at <paramref name="baseline"/>.</summary>
    public static void DrawLine(TagBitmap bmp, double x, double baseline, string line, FontFace face, bool bold, int size, Ink ink)
    {
        var font = FontLibrary.Get(face, bold);
        if (font is null)
        {
            DrawMechLine(bmp, x, baseline, line, size, bold, ink);
            return;
        }

        double k = (double)size / font.UnitsPerEm;
        var filler = new EdgeFiller();
        double penX = x;
        foreach (var r in line.EnumerateRunes())
        {
            int g = font.GlyphIndex(r.Value);
            foreach (var contour in font.Contours(g))
            {
                AddContour(filler, contour, penX, baseline, k);
            }

            penX += font.AdvanceWidth(g) * k;
        }

        filler.Fill(bmp, ink);
    }

    /// <summary>One TrueType contour, mapped to pixels, as edges: implied midpoints, 8 lines per quadratic.</summary>
    private static void AddContour(EdgeFiller filler, OutlinePoint[] pts, double penX, double baseline, double k)
    {
        int n = pts.Length;
        if (n == 0)
        {
            return;
        }

        var xs = new double[n];
        var ys = new double[n];
        for (int i = 0; i < n; i++)
        {
            xs[i] = penX + pts[i].X * k;
            ys[i] = baseline - pts[i].Y * k;
        }

        double sx, sy;
        int first, last;
        if (pts[0].OnCurve)
        {
            sx = xs[0];
            sy = ys[0];
            first = 1;
            last = n - 1;
        }
        else if (pts[n - 1].OnCurve)
        {
            sx = xs[n - 1];
            sy = ys[n - 1];
            first = 0;
            last = n - 2;
        }
        else
        {
            sx = (xs[0] + xs[n - 1]) * 0.5;
            sy = (ys[0] + ys[n - 1]) * 0.5;
            first = 0;
            last = n - 1;
        }

        double cx = sx, cy = sy; // the current point
        bool hasCtrl = false;
        double qx = 0, qy = 0; // the pending control point
        for (int i = first; i <= last; i++)
        {
            if (pts[i].OnCurve)
            {
                if (hasCtrl)
                {
                    Quad(filler, cx, cy, qx, qy, xs[i], ys[i]);
                    hasCtrl = false;
                }
                else
                {
                    filler.Add(cx, cy, xs[i], ys[i]);
                }

                cx = xs[i];
                cy = ys[i];
            }
            else if (hasCtrl)
            {
                double mx = (qx + xs[i]) * 0.5, my = (qy + ys[i]) * 0.5;
                Quad(filler, cx, cy, qx, qy, mx, my);
                cx = mx;
                cy = my;
                qx = xs[i];
                qy = ys[i];
            }
            else
            {
                qx = xs[i];
                qy = ys[i];
                hasCtrl = true;
            }
        }

        if (hasCtrl)
        {
            Quad(filler, cx, cy, qx, qy, sx, sy);
        }
        else
        {
            filler.Add(cx, cy, sx, sy);
        }
    }

    private static void Quad(EdgeFiller filler, double x0, double y0, double cx, double cy, double x1, double y1)
    {
        double px = x0, py = y0;
        for (int n = 1; n <= 8; n++)
        {
            double t = n / 8.0;
            double mt = 1 - t;
            double x = mt * mt * x0 + 2 * t * mt * cx + t * t * x1;
            double y = mt * mt * y0 + 2 * t * mt * cy + t * t * y1;
            filler.Add(px, py, x, y);
            px = x;
            py = y;
        }
    }

    private static void DrawMechLine(TagBitmap bmp, double x, double baseline, string line, int size, bool bold, Ink ink)
    {
        var (_, wt, u, h) = MechMetrics(size, bold);
        double penX = x;
        foreach (var r in line.EnumerateRunes())
        {
            var g = MechGlyphs.Find(r.Value);
            foreach (var poly in g.Lines)
            {
                for (int i = 0; i + 1 < poly.Length; i++)
                {
                    double ax = penX + poly[i].X * u + h, ay = baseline - (poly[i].Y * u + h);
                    double bx = penX + poly[i + 1].X * u + h, by = baseline - (poly[i + 1].Y * u + h);
                    Raster.Segment(bmp, ax, ay, bx, by, wt, ink);
                }
            }

            penX += g.Cols * u + wt + wt;
        }
    }

    // ---------------------------------------------------------------- layout

    /// <summary>
    /// The lines of a text (§6.5 step 2): CR dropped, paragraphs at LF; with <paramref name="wrap"/>, words (runs of
    /// characters other than U+0020) joined greedily with one space while the width stays within the box.
    /// </summary>
    public static List<string> Layout(string text, FontFace face, bool bold, int size, bool wrap, int boxWidth)
    {
        var lines = new List<string>();
        foreach (string paragraph in text.Replace("\r", "").Split('\n'))
        {
            if (!wrap)
            {
                lines.Add(paragraph);
                continue;
            }

            var words = paragraph.Split(' ', StringSplitOptions.RemoveEmptyEntries);
            if (words.Length == 0)
            {
                lines.Add("");
                continue;
            }

            var line = new StringBuilder(words[0]);
            for (int i = 1; i < words.Length; i++)
            {
                string candidate = line + " " + words[i];
                if (MeasureLine(candidate, face, bold, size) <= boxWidth)
                {
                    line.Append(' ').Append(words[i]);
                }
                else
                {
                    lines.Add(line.ToString());
                    line.Clear().Append(words[i]);
                }
            }

            lines.Add(line.ToString());
        }

        return lines;
    }

    /// <summary>Line pitch and block height for a size (§6.5 step 3).</summary>
    public static (double Pitch, double Height) BlockMetrics(int size, double lineSpacing, int lineCount)
    {
        double p = size * 1.2 * lineSpacing;
        double h = (lineCount - 1) * p + 1.2 * size;
        return (p, h);
    }

    /// <summary>The size a box uses: <see cref="TextStyle.Size"/>, or with fit the largest that fits (down to 6).</summary>
    public static int FitSize(string text, TextStyle st, int boxWidth, int boxHeight)
    {
        int s = st.Size;
        if (!st.Fit)
        {
            return s;
        }

        while (s > MinFitSize)
        {
            var lines = Layout(text, st.Face, st.Bold, s, st.Wrap, boxWidth);
            var (_, height) = BlockMetrics(s, st.LineSpacing, lines.Count);
            bool fits = height <= boxHeight && lines.All(l => MeasureLine(l, st.Face, st.Bold, s) <= boxWidth);
            if (fits)
            {
                break;
            }

            s--;
        }

        return s;
    }

    /// <summary>A text laid out in a box (§6.5 steps 2-6); returns the size used. Not clipped to the box.</summary>
    public static int DrawBox(TagBitmap bmp, int x, int y, int w, int h, string text, TextStyle st, Ink ink)
    {
        int s = FitSize(text, st, w, h);
        var lines = Layout(text, st.Face, st.Bold, s, st.Wrap, w);
        var (pitch, height) = BlockMetrics(s, st.LineSpacing, lines.Count);
        double top = st.VAlign switch
        {
            VAlign.Middle => y + (h - height) / 2,
            VAlign.Bottom => y + h - height,
            _ => y,
        };
        for (int k = 0; k < lines.Count; k++)
        {
            if (lines[k].Length == 0)
            {
                continue;
            }

            double baseline = top + 0.95 * s + k * pitch;
            double width = MeasureLine(lines[k], st.Face, st.Bold, s);
            double lx = st.Align switch
            {
                HAlign.Center => x + (w - width) / 2,
                HAlign.Right => x + w - width,
                _ => x,
            };
            DrawLine(bmp, lx, baseline, lines[k], st.Face, st.Bold, s, ink);
        }

        return s;
    }
}
