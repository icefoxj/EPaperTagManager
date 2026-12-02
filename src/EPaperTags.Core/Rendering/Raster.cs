using EPaperTags.Core.Imaging;

namespace EPaperTags.Core.Rendering;

/// <summary>
/// The shape rules of docs/design.md §6.1-§6.4 and §6.10: a pixel is covered when its centre is inside the shape,
/// with every expression evaluated in the order the spec writes it, so the C++ library draws the same pixels.
/// </summary>
public static class Raster
{
    private static readonly double Sqrt2 = Math.Sqrt(2.0);

    // ---------------------------------------------------------------- rect (§6.2)

    /// <summary>Inside the rect shape inset by <paramref name="s"/> (s = 0: the outer shape).</summary>
    private static bool InRect(double px, double py, int x0, int y0, int x1, int y1, int c, int s)
    {
        if (px < x0 + s || px >= x1 - s || py < y0 + s || py >= y1 - s)
        {
            return false;
        }

        if (c <= 0)
        {
            return true;
        }

        double d = c + s * Sqrt2;
        return (px - x0) + (py - y0) >= d
               && (x1 - px) + (py - y0) >= d
               && (x1 - px) + (y1 - py) >= d
               && (px - x0) + (y1 - py) >= d;
    }

    /// <summary>A rect with an optional 45° corner cut; the stroke lies inside the box, drawn over the fill.</summary>
    public static void Rect(TagBitmap bmp, int x, int y, int w, int h, Ink? fill, Ink? stroke, int strokeWidth, int cut)
    {
        if (w <= 0 || h <= 0)
        {
            return;
        }

        int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
        int s = stroke is null ? 0 : Math.Max(0, strokeWidth);
        int cx0 = Math.Max(0, x0), cy0 = Math.Max(0, y0), cx1 = Math.Min(bmp.Width, x1), cy1 = Math.Min(bmp.Height, y1);
        for (int j = cy0; j < cy1; j++)
        {
            double py = j + 0.5;
            for (int i = cx0; i < cx1; i++)
            {
                double px = i + 0.5;
                if (!InRect(px, py, x0, y0, x1, y1, cut, 0))
                {
                    continue;
                }

                bool inner = s == 0 || InRect(px, py, x0, y0, x1, y1, cut, s);
                if (inner)
                {
                    if (fill is Ink f)
                    {
                        bmp.Pixels[j * bmp.Width + i] = f;
                    }
                }
                else if (stroke is Ink st)
                {
                    bmp.Pixels[j * bmp.Width + i] = st;
                }
            }
        }
    }

    // ---------------------------------------------------------------- ellipse (§6.3)

    private static bool InEllipse(double px, double py, double cx, double cy, double a, double b)
    {
        if (a <= 0 || b <= 0)
        {
            return false;
        }

        double u = (px - cx) / a;
        double v = (py - cy) / b;
        return u * u + v * v <= 1.0;
    }

    public static void Ellipse(TagBitmap bmp, int x, int y, int w, int h, Ink? fill, Ink? stroke, int strokeWidth)
    {
        if (w <= 0 || h <= 0)
        {
            return;
        }

        double cx = x + w / 2.0, cy = y + h / 2.0, a = w / 2.0, b = h / 2.0;
        int s = stroke is null ? 0 : Math.Max(0, strokeWidth);
        int cx0 = Math.Max(0, x), cy0 = Math.Max(0, y), cx1 = Math.Min(bmp.Width, x + w), cy1 = Math.Min(bmp.Height, y + h);
        for (int j = cy0; j < cy1; j++)
        {
            double py = j + 0.5;
            for (int i = cx0; i < cx1; i++)
            {
                double px = i + 0.5;
                if (!InEllipse(px, py, cx, cy, a, b))
                {
                    continue;
                }

                bool inner = s == 0 || InEllipse(px, py, cx, cy, a - s, b - s);
                if (inner)
                {
                    if (fill is Ink f)
                    {
                        bmp.Pixels[j * bmp.Width + i] = f;
                    }
                }
                else if (stroke is Ink st)
                {
                    bmp.Pixels[j * bmp.Width + i] = st;
                }
            }
        }
    }

    // ---------------------------------------------------------------- line (§6.4)

    /// <summary>A line between two pixels (end points at their centres), square ends.</summary>
    public static void Line(TagBitmap bmp, int x1, int y1, int x2, int y2, int width, Ink ink) =>
        Segment(bmp, x1 + 0.5, y1 + 0.5, x2 + 0.5, y2 + 0.5, width, ink);

    /// <summary>A segment with float end points and square ends (the mech font's strokes).</summary>
    public static void Segment(TagBitmap bmp, double ax, double ay, double bx, double by, double width, Ink ink)
    {
        if (width <= 0)
        {
            return;
        }

        double ex = bx - ax, ey = by - ay;
        double len = Math.Sqrt(ex * ex + ey * ey);
        double dx, dy;
        if (len == 0)
        {
            dx = 1;
            dy = 0;
        }
        else
        {
            dx = ex / len;
            dy = ey / len;
        }

        double nx = -dy, ny = dx;
        double mx = (ax + bx) * 0.5, my = (ay + by) * 0.5;
        double h = width / 2.0;
        double half = len / 2.0 + h;

        // Bounding box of the four corners M ± d·half ± n·h
        double minX = double.MaxValue, minY = double.MaxValue, maxX = double.MinValue, maxY = double.MinValue;
        for (int sa = -1; sa <= 1; sa += 2)
        {
            for (int sb = -1; sb <= 1; sb += 2)
            {
                double cxp = mx + sa * dx * half + sb * nx * h;
                double cyp = my + sa * dy * half + sb * ny * h;
                minX = Math.Min(minX, cxp);
                maxX = Math.Max(maxX, cxp);
                minY = Math.Min(minY, cyp);
                maxY = Math.Max(maxY, cyp);
            }
        }

        int i0 = Math.Max(0, (int)Math.Floor(minX)), i1 = Math.Min(bmp.Width - 1, (int)Math.Ceiling(maxX));
        int j0 = Math.Max(0, (int)Math.Floor(minY)), j1 = Math.Min(bmp.Height - 1, (int)Math.Ceiling(maxY));
        for (int j = j0; j <= j1; j++)
        {
            double py = j + 0.5;
            for (int i = i0; i <= i1; i++)
            {
                double px = i + 0.5;
                double qx = px - mx, qy = py - my;
                double along = qx * dx + qy * dy;
                double across = qx * nx + qy * ny;
                if (-h <= across && across < h && -half <= along && along < half)
                {
                    bmp.Pixels[j * bmp.Width + i] = ink;
                }
            }
        }
    }

    /// <summary>Round half up, the rounding of the spec (C#'s Math.Round rounds half to even).</summary>
    public static int RoundHalfUp(double v) => (int)Math.Floor(v + 0.5);
}

/// <summary>
/// Polygon filling with the non-zero rule at pixel centres (docs/design.md §6.5): the glyphs of a text line are
/// collected as edges and filled together.
/// </summary>
public sealed class EdgeFiller
{
    private readonly List<(double X0, double Y0, double X1, double Y1)> _edges = [];
    private double _minY = double.MaxValue, _maxY = double.MinValue;

    public int Count => _edges.Count;

    public void Clear()
    {
        _edges.Clear();
        _minY = double.MaxValue;
        _maxY = double.MinValue;
    }

    public void Add(double x0, double y0, double x1, double y1)
    {
        if (y0 == y1)
        {
            return; // horizontal edges never cross a row centre
        }

        _edges.Add((x0, y0, x1, y1));
        _minY = Math.Min(_minY, Math.Min(y0, y1));
        _maxY = Math.Max(_maxY, Math.Max(y0, y1));
    }

    public void Fill(TagBitmap bmp, Ink ink)
    {
        if (_edges.Count == 0)
        {
            return;
        }

        int j0 = Math.Max(0, (int)Math.Floor(_minY));
        int j1 = Math.Min(bmp.Height - 1, (int)Math.Ceiling(_maxY));
        var crossings = new List<(double X, int W)>();
        for (int j = j0; j <= j1; j++)
        {
            double yc = j + 0.5;
            crossings.Clear();
            foreach (var (x0, y0, x1, y1) in _edges)
            {
                int w;
                if (y0 <= yc && yc < y1)
                {
                    w = 1;
                }
                else if (y1 <= yc && yc < y0)
                {
                    w = -1;
                }
                else
                {
                    continue;
                }

                crossings.Add((x0 + (yc - y0) * (x1 - x0) / (y1 - y0), w));
            }

            if (crossings.Count < 2)
            {
                continue;
            }

            // Spans of zero width cover nothing, so the order of equal crossings does not matter.
            crossings.Sort((a, b) => a.X.CompareTo(b.X));
            int winding = 0;
            for (int k = 0; k < crossings.Count - 1; k++)
            {
                winding += crossings[k].W;
                if (winding == 0)
                {
                    continue;
                }

                int ia = Math.Max(0, (int)Math.Ceiling(crossings[k].X - 0.5));
                int ib = Math.Min(bmp.Width - 1, (int)Math.Ceiling(crossings[k + 1].X - 0.5) - 1);
                for (int i = ia; i <= ib; i++)
                {
                    bmp.Pixels[j * bmp.Width + i] = ink;
                }
            }
        }
    }
}
