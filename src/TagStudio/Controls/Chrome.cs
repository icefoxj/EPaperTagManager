using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

namespace TagStudio.Controls;

/// <summary>Geometry helpers of the mech look: rectangles with 45° corner cuts.</summary>
public static class Chamfer
{
    /// <summary>Polygon of a rectangle with 45° cuts; <paramref name="corners"/> bits: 1 TL, 2 TR, 4 BR, 8 BL.</summary>
    public static StreamGeometry Geometry(Rect r, double cut, int corners = 0b0101)
    {
        double c = Math.Min(cut, Math.Min(r.Width, r.Height) / 2);
        var g = new StreamGeometry();
        using (var ctx = g.Open())
        {
            double l = r.Left, t = r.Top, rr = r.Right, b = r.Bottom;
            bool tl = (corners & 1) != 0, tr = (corners & 2) != 0, br = (corners & 4) != 0, bl = (corners & 8) != 0;
            ctx.BeginFigure(new Point(tl ? l + c : l, t), true, true);
            ctx.LineTo(new Point(tr ? rr - c : rr, t), true, false);
            if (tr) ctx.LineTo(new Point(rr, t + c), true, false);
            ctx.LineTo(new Point(rr, br ? b - c : b), true, false);
            if (br) ctx.LineTo(new Point(rr - c, b), true, false);
            ctx.LineTo(new Point(bl ? l + c : l, b), true, false);
            if (bl) ctx.LineTo(new Point(l, b - c), true, false);
            ctx.LineTo(new Point(l, tl ? t + c : t), true, false);
        }
        g.Freeze();
        return g;
    }

    public static Pen Pen(Brush b, double w)
    {
        var p = new Pen(b, w) { LineJoin = PenLineJoin.Miter };
        p.Freeze();
        return p;
    }

    /// <summary>Diagonal hazard stripes clipped to <paramref name="r"/>.</summary>
    public static void Hazard(DrawingContext dc, Rect r, Brush stripe, double pitch = 10)
    {
        dc.PushClip(new RectangleGeometry(r));
        var g = new StreamGeometry();
        using (var ctx = g.Open())
        {
            double h = r.Height;
            for (double x = r.Left - h; x < r.Right; x += pitch)
            {
                ctx.BeginFigure(new Point(x, r.Bottom), true, true);
                ctx.LineTo(new Point(x + h, r.Top), false, false);
                ctx.LineTo(new Point(x + h + pitch / 2, r.Top), false, false);
                ctx.LineTo(new Point(x + pitch / 2, r.Bottom), false, false);
            }
        }
        g.Freeze();
        dc.DrawGeometry(stripe, null, g);
        dc.Pop();
    }

    public static void Brackets(DrawingContext dc, Rect r, double len, Pen pen)
    {
        double l = r.Left, t = r.Top, rr = r.Right, b = r.Bottom;
        dc.DrawLine(pen, new Point(l, t + len), new Point(l, t));
        dc.DrawLine(pen, new Point(l, t), new Point(l + len, t));
        dc.DrawLine(pen, new Point(rr - len, t), new Point(rr, t));
        dc.DrawLine(pen, new Point(rr, t), new Point(rr, t + len));
        dc.DrawLine(pen, new Point(rr, b - len), new Point(rr, b));
        dc.DrawLine(pen, new Point(rr, b), new Point(rr - len, b));
        dc.DrawLine(pen, new Point(l + len, b), new Point(l, b));
        dc.DrawLine(pen, new Point(l, b), new Point(l, b - len));
    }
}

/// <summary>A filled / stroked chamfered rectangle (used in button and field templates).</summary>
public sealed class ChamferShape : FrameworkElement
{
    public static readonly DependencyProperty FillProperty = DependencyProperty.Register(nameof(Fill), typeof(Brush), typeof(ChamferShape),
        new FrameworkPropertyMetadata(null, FrameworkPropertyMetadataOptions.AffectsRender));
    public static readonly DependencyProperty StrokeProperty = DependencyProperty.Register(nameof(Stroke), typeof(Brush), typeof(ChamferShape),
        new FrameworkPropertyMetadata(null, FrameworkPropertyMetadataOptions.AffectsRender));
    public static readonly DependencyProperty StrokeThicknessProperty = DependencyProperty.Register(nameof(StrokeThickness), typeof(double), typeof(ChamferShape),
        new FrameworkPropertyMetadata(1.0, FrameworkPropertyMetadataOptions.AffectsRender));
    public static readonly DependencyProperty CutProperty = DependencyProperty.Register(nameof(Cut), typeof(double), typeof(ChamferShape),
        new FrameworkPropertyMetadata(6.0, FrameworkPropertyMetadataOptions.AffectsRender));
    public static readonly DependencyProperty CornersProperty = DependencyProperty.Register(nameof(Corners), typeof(int), typeof(ChamferShape),
        new FrameworkPropertyMetadata(0b0101, FrameworkPropertyMetadataOptions.AffectsRender));

    public Brush? Fill { get => (Brush?)GetValue(FillProperty); set => SetValue(FillProperty, value); }
    public Brush? Stroke { get => (Brush?)GetValue(StrokeProperty); set => SetValue(StrokeProperty, value); }
    public double StrokeThickness { get => (double)GetValue(StrokeThicknessProperty); set => SetValue(StrokeThicknessProperty, value); }
    public double Cut { get => (double)GetValue(CutProperty); set => SetValue(CutProperty, value); }
    public int Corners { get => (int)GetValue(CornersProperty); set => SetValue(CornersProperty, value); }

    protected override void OnRender(DrawingContext dc)
    {
        double s = Stroke is null ? 0 : StrokeThickness;
        var r = new Rect(s / 2, s / 2, Math.Max(0, ActualWidth - s), Math.Max(0, ActualHeight - s));
        dc.DrawGeometry(Fill, Stroke is null ? null : Chamfer.Pen(Stroke, s), Chamfer.Geometry(r, Cut, Corners));
    }
}

/// <summary>Hazard-stripe bar.</summary>
public sealed class HazardBar : FrameworkElement
{
    public static readonly DependencyProperty StripeProperty = DependencyProperty.Register(nameof(Stripe), typeof(Brush), typeof(HazardBar),
        new FrameworkPropertyMetadata(Theme.Yellow, FrameworkPropertyMetadataOptions.AffectsRender));
    public static readonly DependencyProperty PitchProperty = DependencyProperty.Register(nameof(Pitch), typeof(double), typeof(HazardBar),
        new FrameworkPropertyMetadata(12.0, FrameworkPropertyMetadataOptions.AffectsRender));

    public Brush Stripe { get => (Brush)GetValue(StripeProperty); set => SetValue(StripeProperty, value); }
    public double Pitch { get => (double)GetValue(PitchProperty); set => SetValue(PitchProperty, value); }

    protected override void OnRender(DrawingContext dc) => Chamfer.Hazard(dc, new Rect(RenderSize), Stripe, Pitch);
}

/// <summary>A row of short "speed dashes".</summary>
public sealed class SpeedDashes : FrameworkElement
{
    public static readonly DependencyProperty DashBrushProperty = DependencyProperty.Register(nameof(DashBrush), typeof(Brush), typeof(SpeedDashes),
        new FrameworkPropertyMetadata(Brushes.Gray, FrameworkPropertyMetadataOptions.AffectsRender));
    public static readonly DependencyProperty CountProperty = DependencyProperty.Register(nameof(Count), typeof(int), typeof(SpeedDashes),
        new FrameworkPropertyMetadata(5, FrameworkPropertyMetadataOptions.AffectsRender | FrameworkPropertyMetadataOptions.AffectsMeasure));

    public Brush DashBrush { get => (Brush)GetValue(DashBrushProperty); set => SetValue(DashBrushProperty, value); }
    public int Count { get => (int)GetValue(CountProperty); set => SetValue(CountProperty, value); }

    protected override Size MeasureOverride(Size availableSize) => new(Count * 9, 3);

    protected override void OnRender(DrawingContext dc)
    {
        double y = Math.Round(ActualHeight / 2 - 1);
        for (int i = 0; i < Count; i++)
        {
            double w = i == 0 ? 10 : 6;
            double x = i == 0 ? 0 : 6 + i * 9;
            var g = new StreamGeometry();
            using (var ctx = g.Open())
            {
                ctx.BeginFigure(new Point(x + 2, y), true, true);
                ctx.LineTo(new Point(x + w + 2, y), false, false);
                ctx.LineTo(new Point(x + w, y + 3), false, false);
                ctx.LineTo(new Point(x, y + 3), false, false);
            }
            dc.DrawGeometry(DashBrush, null, g);
        }
    }
}

/// <summary>A small diamond status lamp.</summary>
public sealed class Led : FrameworkElement
{
    public static readonly DependencyProperty IsOnProperty = DependencyProperty.Register(nameof(IsOn), typeof(bool), typeof(Led),
        new FrameworkPropertyMetadata(false, FrameworkPropertyMetadataOptions.AffectsRender));
    public static readonly DependencyProperty OnBrushProperty = DependencyProperty.Register(nameof(OnBrush), typeof(Brush), typeof(Led),
        new FrameworkPropertyMetadata(Brushes.LimeGreen, FrameworkPropertyMetadataOptions.AffectsRender));

    public bool IsOn { get => (bool)GetValue(IsOnProperty); set => SetValue(IsOnProperty, value); }
    public Brush OnBrush { get => (Brush)GetValue(OnBrushProperty); set => SetValue(OnBrushProperty, value); }

    private static readonly Brush OffFill = Frozen(Color.FromRgb(0x2A, 0x2F, 0x35));
    private static readonly Pen OffPen = Chamfer.Pen(Frozen(Color.FromRgb(0x3A, 0x40, 0x48)), 1);

    private static SolidColorBrush Frozen(Color c) { var b = new SolidColorBrush(c); b.Freeze(); return b; }

    protected override Size MeasureOverride(Size availableSize) => new(12, 12);

    protected override void OnRender(DrawingContext dc)
    {
        double cx = ActualWidth / 2, cy = ActualHeight / 2, r = Math.Min(cx, cy) - 0.5;
        var g = new StreamGeometry();
        using (var ctx = g.Open())
        {
            ctx.BeginFigure(new Point(cx, cy - r), true, true);
            ctx.LineTo(new Point(cx + r, cy), true, false);
            ctx.LineTo(new Point(cx, cy + r), true, false);
            ctx.LineTo(new Point(cx - r, cy), true, false);
        }
        dc.DrawGeometry(IsOn ? OnBrush : OffFill, IsOn ? null : OffPen, g);
    }
}

/// <summary>
/// The house panel: chamfered plate, a header in the stroke font with a yellow tab, a rule and
/// speed dashes, optional corner brackets. The child sits below the header.
/// </summary>
public sealed class MechPanel : Decorator
{
    public static readonly DependencyProperty HeaderProperty = DependencyProperty.Register(nameof(Header), typeof(string), typeof(MechPanel),
        new FrameworkPropertyMetadata("", FrameworkPropertyMetadataOptions.AffectsRender | FrameworkPropertyMetadataOptions.AffectsMeasure));
    public static readonly DependencyProperty SubHeaderProperty = DependencyProperty.Register(nameof(SubHeader), typeof(string), typeof(MechPanel),
        new FrameworkPropertyMetadata("", FrameworkPropertyMetadataOptions.AffectsRender));
    public static readonly DependencyProperty AccentProperty = DependencyProperty.Register(nameof(Accent), typeof(Brush), typeof(MechPanel),
        new FrameworkPropertyMetadata(Theme.Yellow, FrameworkPropertyMetadataOptions.AffectsRender));
    public static readonly DependencyProperty BracketsProperty = DependencyProperty.Register(nameof(Brackets), typeof(bool), typeof(MechPanel),
        new FrameworkPropertyMetadata(false, FrameworkPropertyMetadataOptions.AffectsRender));
    public static readonly DependencyProperty PaddingProperty = DependencyProperty.Register(nameof(Padding), typeof(Thickness), typeof(MechPanel),
        new FrameworkPropertyMetadata(new Thickness(10, 6, 10, 10), FrameworkPropertyMetadataOptions.AffectsMeasure));
    public static readonly DependencyProperty CutProperty = DependencyProperty.Register(nameof(Cut), typeof(double), typeof(MechPanel),
        new FrameworkPropertyMetadata(10.0, FrameworkPropertyMetadataOptions.AffectsRender));

    public string Header { get => (string)GetValue(HeaderProperty); set => SetValue(HeaderProperty, value); }
    public string SubHeader { get => (string)GetValue(SubHeaderProperty); set => SetValue(SubHeaderProperty, value); }
    public Brush Accent { get => (Brush)GetValue(AccentProperty); set => SetValue(AccentProperty, value); }
    public bool Brackets { get => (bool)GetValue(BracketsProperty); set => SetValue(BracketsProperty, value); }
    public Thickness Padding { get => (Thickness)GetValue(PaddingProperty); set => SetValue(PaddingProperty, value); }
    public double Cut { get => (double)GetValue(CutProperty); set => SetValue(CutProperty, value); }

    private double HeaderHeight => string.IsNullOrEmpty(Header) ? 0 : 26;

    protected override Size MeasureOverride(Size constraint)
    {
        var p = Padding;
        double extraW = p.Left + p.Right, extraH = p.Top + p.Bottom + HeaderHeight;
        if (Child is null) return new Size(extraW, extraH);
        Child.Measure(new Size(Math.Max(0, constraint.Width - extraW), Math.Max(0, constraint.Height - extraH)));
        return new Size(Child.DesiredSize.Width + extraW, Child.DesiredSize.Height + extraH);
    }

    protected override Size ArrangeOverride(Size arrangeSize)
    {
        var p = Padding;
        Child?.Arrange(new Rect(p.Left, p.Top + HeaderHeight,
            Math.Max(0, arrangeSize.Width - p.Left - p.Right), Math.Max(0, arrangeSize.Height - p.Top - p.Bottom - HeaderHeight)));
        return arrangeSize;
    }

    protected override void OnRender(DrawingContext dc)
    {
        var r = new Rect(0.5, 0.5, Math.Max(0, ActualWidth - 1), Math.Max(0, ActualHeight - 1));
        dc.DrawGeometry(Theme.Panel, Chamfer.Pen(Theme.Line, 1), Chamfer.Geometry(r, Cut));
        if (HeaderHeight > 0)
        {
            // yellow tab with a 45° end, header text, rule, dashes
            var tab = new StreamGeometry();
            using (var ctx = tab.Open())
            {
                ctx.BeginFigure(new Point(1, Cut + 1), true, true);
                ctx.LineTo(new Point(Cut + 1, 1), false, false);
                ctx.LineTo(new Point(Cut + 5, 1), false, false);
                ctx.LineTo(new Point(5, Cut + 5), false, false);
                ctx.LineTo(new Point(5, 22), false, false);
                ctx.LineTo(new Point(1, 22), false, false);
            }
            dc.DrawGeometry(Accent, null, tab);
            MechFont.Draw(dc, Header, 16, 8, 10, 1.6, Theme.White);
            double hw = MechFont.Width(Header, 10, 1.6);
            double x0 = 16 + hw + 10;
            if (!string.IsNullOrEmpty(SubHeader))
            {
                var ft = new FormattedText(SubHeader, System.Globalization.CultureInfo.InvariantCulture, FlowDirection.LeftToRight,
                    Theme.BodyFace, 11, Theme.Dim, VisualTreeHelper.GetDpi(this).PixelsPerDip);
                dc.DrawText(ft, new Point(x0, 6));
                x0 += ft.Width + 10;
            }
            double xEnd = ActualWidth - 50;
            if (xEnd > x0) dc.DrawLine(Chamfer.Pen(Theme.Line, 1), new Point(x0, 13.5), new Point(xEnd, 13.5));
            for (int i = 0; i < 4; i++)
                dc.DrawRectangle(i == 0 ? Accent : Theme.Line, null, new Rect(ActualWidth - 44 + i * 9, 12, 6, 3));
        }
        if (Brackets)
            Chamfer.Brackets(dc, new Rect(4.5, HeaderHeight + 2.5, Math.Max(0, ActualWidth - 9), Math.Max(0, ActualHeight - HeaderHeight - 7)), 9,
                Chamfer.Pen(Accent, 1.5));
    }
}

/// <summary>Palette and fonts (the house palette, as in LineStudio LF-01 and the CardputerZero HUDs).</summary>
public static class Theme
{
    public static readonly SolidColorBrush Bg = Make(0x15171A);
    public static readonly SolidColorBrush Panel = Make(0x1F2328);
    public static readonly SolidColorBrush PanelHi = Make(0x272C32);
    public static readonly SolidColorBrush Field = Make(0x111316);
    public static readonly SolidColorBrush Line = Make(0x3A4048);
    public static readonly SolidColorBrush Dim = Make(0x8A929C);
    public static readonly SolidColorBrush White = Make(0xF2F2F2);
    public static readonly SolidColorBrush Yellow = Make(0xFFCC00);
    public static readonly SolidColorBrush Cyan = Make(0x3FC8FF);
    public static readonly SolidColorBrush Green = Make(0x38D47A);
    public static readonly SolidColorBrush Red = Make(0xE0102A);    // faults: deeper red, apart from the warning red-orange
    public static readonly SolidColorBrush Warn = Make(0xFF5533);   // warnings / caution: red-orange (amber was too close to the yellow)
    public static readonly SolidColorBrush Violet = Make(0xB48CFF);

    public static readonly Typeface BodyFace = new(new FontFamily("Bahnschrift"), FontStyles.Normal, FontWeights.Normal, FontStretches.Normal);
    public static readonly Typeface MonoFace = new(new FontFamily("Cascadia Mono, Consolas"), FontStyles.Normal, FontWeights.Normal, FontStretches.Normal);

    private static SolidColorBrush Make(int rgb)
    {
        var b = new SolidColorBrush(Color.FromRgb((byte)(rgb >> 16), (byte)(rgb >> 8), (byte)rgb));
        b.Freeze();
        return b;
    }
}
