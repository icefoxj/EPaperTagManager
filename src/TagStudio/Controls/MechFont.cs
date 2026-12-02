using System.Windows;
using System.Windows.Media;
using EPaperTags.Core.Text;

namespace TagStudio.Controls;

/// <summary>
/// The house mech stroke font for the UI, drawn as WPF geometry from the same glyph table the tag renderer uses
/// (<see cref="MechGlyphs"/>). Centre lines on a grid 6 units tall, square caps, mitred joins.
/// </summary>
public static class MechFont
{
    private const double GridCap = 6.0;

    private static double Advance(MechGlyphs.Glyph g, double cap, double weight, double spacing) =>
        g.Cols * (cap - weight) / GridCap + weight + spacing;

    /// <summary>Width in pixels of <paramref name="text"/> at the given cap height and stroke weight.</summary>
    public static double Width(string text, double cap, double weight, double? spacing = null)
    {
        double sp = spacing ?? weight;
        double w = 0;
        foreach (char c in text)
        {
            w += Advance(MechGlyphs.Find(c), cap, weight, sp);
        }

        return text.Length > 0 ? w - sp : 0;
    }

    /// <summary>Centre-line geometry of the text, top-left at (x, y); stroke it with <see cref="Pen"/>.</summary>
    public static Geometry Build(string text, double x, double y, double cap, double weight, double? spacing = null)
    {
        double sp = spacing ?? weight;
        double u = (cap - weight) / GridCap, h = weight / 2, baseline = y + cap;
        var geo = new StreamGeometry();
        using (var ctx = geo.Open())
        {
            foreach (char c in text)
            {
                var g = MechGlyphs.Find(c);
                foreach (var line in g.Lines)
                {
                    double gx = x;
                    Point P((double X, double Y) q) => new(gx + q.X * u + h, baseline - (q.Y * u + h));
                    ctx.BeginFigure(P(line[0]), false, false);
                    for (int k = 1; k < line.Length; k++)
                    {
                        ctx.LineTo(P(line[k]), true, true);
                    }
                }

                x += Advance(g, cap, weight, sp);
            }
        }

        geo.Freeze();
        return geo;
    }

    public static Pen Pen(Brush brush, double weight)
    {
        var pen = new Pen(brush, weight)
        {
            StartLineCap = PenLineCap.Square,
            EndLineCap = PenLineCap.Square,
            LineJoin = PenLineJoin.Miter,
            MiterLimit = 4,
        };
        pen.Freeze();
        return pen;
    }

    /// <summary>Draws text at (x, y) = top-left (or centre / right edge with <paramref name="align"/>).</summary>
    public static void Draw(DrawingContext dc, string text, double x, double y, double cap, double weight, Brush brush,
        TextAlignment align = TextAlignment.Left)
    {
        if (string.IsNullOrEmpty(text))
        {
            return;
        }

        double w = Width(text, cap, weight);
        if (align == TextAlignment.Center)
        {
            x -= w / 2;
        }
        else if (align == TextAlignment.Right)
        {
            x -= w;
        }

        dc.DrawGeometry(null, Pen(brush, weight), Build(text, x, y, cap, weight));
    }
}
