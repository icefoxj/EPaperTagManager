using System.Windows;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using TagStudio.ViewModels;

namespace TagStudio.Controls;

/// <summary>
/// The tag on screen: the rendered bitmap (what the tag will show) in paper colours, inside a drawn tag body, at the
/// largest whole zoom that fits. In the editor (<see cref="Bitmap"/> not set) it shows the selection and passes the
/// mouse to the view model in design pixels; with <see cref="Bitmap"/> set it is a still preview (test pattern).
/// </summary>
public sealed class TagCanvas : FrameworkElement
{
    public static readonly DependencyProperty BitmapProperty = DependencyProperty.Register(nameof(Bitmap), typeof(TagBitmap),
        typeof(TagCanvas), new FrameworkPropertyMetadata(null, FrameworkPropertyMetadataOptions.AffectsRender, (d, _) => ((TagCanvas)d).Invalidate()));

    public static readonly DependencyProperty CaptionProperty = DependencyProperty.Register(nameof(Caption), typeof(string),
        typeof(TagCanvas), new FrameworkPropertyMetadata("", FrameworkPropertyMetadataOptions.AffectsRender));

    /// <summary>A still bitmap to show instead of the editor's design.</summary>
    public TagBitmap? Bitmap { get => (TagBitmap?)GetValue(BitmapProperty); set => SetValue(BitmapProperty, value); }

    /// <summary>The small label on the tag body (size, zoom).</summary>
    public string Caption { get => (string)GetValue(CaptionProperty); set => SetValue(CaptionProperty, value); }

    // paper colours of an e-paper screen (the yellow is the tag's, darker than the house yellow)
    private static readonly Color Paper = Color.FromRgb(0xF4, 0xF1, 0xE8);
    private static readonly Color InkBlack = Color.FromRgb(0x16, 0x18, 0x1B);
    private static readonly Color InkRed = Color.FromRgb(0xC8, 0x10, 0x2E);
    private static readonly Color InkYellow = Color.FromRgb(0xE3, 0xB5, 0x05);

    // the tag body: light grey (house rule: grey, never white), graphite inner bevel
    private static readonly Brush Body = Freeze(new SolidColorBrush(Color.FromRgb(0xA7, 0xAB, 0xB1)));
    private static readonly Brush BodyEdge = Freeze(new SolidColorBrush(Color.FromRgb(0x6E, 0x74, 0x7C)));
    private static readonly Brush Bevel = Freeze(new SolidColorBrush(Color.FromRgb(0x2A, 0x2F, 0x35)));
    private static readonly Brush BodyInk = Freeze(new SolidColorBrush(Color.FromRgb(0x2A, 0x2F, 0x35)));
    private static readonly Pen GridPen = Freeze(new Pen(Freeze(new SolidColorBrush(Color.FromArgb(0x30, 0x16, 0x18, 0x1B))), 1));
    private static readonly Pen SelectPen = Freeze(new Pen(Theme.Yellow, 1.5));
    private static readonly Pen SelectDark = Freeze(new Pen(Theme.Bg, 3.5));
    private static readonly Pen LockedPen = Freeze(new Pen(Theme.Dim, 1.5) { DashStyle = DashStyles.Dash });
    private static readonly Pen PendingPen = Freeze(new Pen(Theme.Yellow, 1.5) { DashStyle = DashStyles.Dash });
    private static readonly Pen HandlePen = Freeze(new Pen(Theme.Bg, 1.5));
    private static readonly Pen UnseenPen = Freeze(new Pen(Theme.Warn, 1.5));

    private const double BodyMargin = 18; // tag body around the screen, in screen pixels
    private const double HandleSize = 8;

    private WriteableBitmap? _image;
    private MainViewModel? _vm;
    private double _zoom = 1;
    private Point _origin;

    public TagCanvas()
    {
        Focusable = true;
        FocusVisualStyle = null;
        ClipToBounds = true;
        RenderOptions.SetBitmapScalingMode(this, BitmapScalingMode.NearestNeighbor);
        DataContextChanged += (_, _) => Attach(DataContext as MainViewModel);
    }

    private void Attach(MainViewModel? vm)
    {
        if (_vm is not null)
        {
            _vm.CanvasChanged -= Invalidate;
        }

        _vm = vm;
        if (_vm is not null)
        {
            _vm.CanvasChanged += Invalidate;
        }

        Invalidate();
    }

    private bool IsEditor => Bitmap is null && _vm is not null;

    private TagBitmap? Shown => Bitmap ?? _vm?.Rendered;

    private void Invalidate()
    {
        var bmp = Shown;
        if (bmp is not null)
        {
            if (_image is null || _image.PixelWidth != bmp.Width || _image.PixelHeight != bmp.Height)
            {
                _image = new WriteableBitmap(bmp.Width, bmp.Height, 96, 96, PixelFormats.Bgra32, null);
            }

            var px = new byte[bmp.Width * bmp.Height * 4];
            for (int i = 0; i < bmp.Pixels.Length; i++)
            {
                var c = bmp.Pixels[i] switch { Ink.Black => InkBlack, Ink.Red => InkRed, Ink.Yellow => InkYellow, _ => Paper };
                px[i * 4] = c.B;
                px[i * 4 + 1] = c.G;
                px[i * 4 + 2] = c.R;
                px[i * 4 + 3] = 255;
            }

            _image.WritePixels(new Int32Rect(0, 0, bmp.Width, bmp.Height), px, bmp.Width * 4, 0);
        }

        InvalidateVisual();
    }

    /// <summary>The whole zoom that fits (fractional below 1×).</summary>
    public double Zoom => _zoom;

    protected override void OnRender(DrawingContext dc)
    {
        dc.DrawRectangle(Brushes.Transparent, null, new Rect(RenderSize)); // takes the mouse everywhere
        var bmp = Shown;
        if (bmp is null || _image is null)
        {
            return;
        }

        double availW = RenderSize.Width - 2 * BodyMargin - 6, availH = RenderSize.Height - 2 * BodyMargin - 30;
        double fit = Math.Min(availW / bmp.Width, availH / bmp.Height);
        _zoom = fit >= 1 ? Math.Floor(fit) : Math.Max(0.25, fit);
        double w = bmp.Width * _zoom, h = bmp.Height * _zoom;
        _origin = new Point(Math.Round((RenderSize.Width - w) / 2), Math.Round((RenderSize.Height - h) / 2));
        var screen = new Rect(_origin, new Size(w, h));

        // tag body, bevel, screen
        var body = new Rect(screen.X - BodyMargin, screen.Y - BodyMargin, w + 2 * BodyMargin, h + 2 * BodyMargin + 14);
        dc.DrawGeometry(Body, Chamfer.Pen(BodyEdge, 1.5), Chamfer.Geometry(body, 14, 0b0101));
        var bevel = Rect.Inflate(screen, 4, 4);
        dc.DrawGeometry(Bevel, null, Chamfer.Geometry(bevel, 5, 0b0101));
        dc.DrawImage(_image, screen);
        string caption = Caption.Length > 0 ? Caption : $"{bmp.Width}X{bmp.Height}";
        MechFont.Draw(dc, caption + $"   ZOOM {(_zoom >= 1 ? _zoom.ToString("0") : _zoom.ToString("0.##"))}X", body.Left + 14,
            body.Bottom - 17, 7, 1.3, BodyInk);
        MechFont.Draw(dc, "ET-01", body.Right - 14, body.Bottom - 17, 7, 1.3, BodyInk, TextAlignment.Right);

        // pixel grid
        if (_zoom >= 6)
        {
            var grid = new StreamGeometry();
            using (var g = grid.Open())
            {
                for (int x = 1; x < bmp.Width; x++)
                {
                    double sx = screen.X + x * _zoom + 0.5;
                    g.BeginFigure(new Point(sx, screen.Y), false, false);
                    g.LineTo(new Point(sx, screen.Bottom), true, false);
                }

                for (int y = 1; y < bmp.Height; y++)
                {
                    double sy = screen.Y + y * _zoom + 0.5;
                    g.BeginFigure(new Point(screen.X, sy), false, false);
                    g.LineTo(new Point(screen.Right, sy), true, false);
                }
            }

            grid.Freeze();
            dc.DrawGeometry(null, GridPen, grid);
        }

        if (!IsEditor)
        {
            return;
        }

        var vm = _vm!;
        dc.PushClip(new RectangleGeometry(Rect.Inflate(screen, HandleSize, HandleSize)));

        // rows of the drawing the tag does not show (the 2.1" tag shows 122 of its 128 rows)
        if (vm.Profile is { } p && vm.Design.Width == p.Width && vm.Design.Height > p.VisibleHeight)
        {
            var unseen = new Rect(screen.X, screen.Y + p.VisibleHeight * _zoom, w, (vm.Design.Height - p.VisibleHeight) * _zoom);
            Chamfer.Hazard(dc, unseen, Theme.Yellow, 12);
            dc.DrawLine(UnseenPen, unseen.TopLeft, unseen.TopRight);
        }

        if (vm.Selected is { } sel)
        {
            if (sel is LineElement l)
            {
                var a = ToScreen(l.X1 + 0.5, l.Y1 + 0.5);
                var b = ToScreen(l.X2 + 0.5, l.Y2 + 0.5);
                dc.DrawLine(SelectDark, a, b);
                dc.DrawLine(sel.Locked ? LockedPen : SelectPen, a, b);
                if (!sel.Locked)
                {
                    DrawHandle(dc, a);
                    DrawHandle(dc, b);
                }
            }
            else
            {
                var r = BoxOnScreen(sel);
                if (sel.Locked || vm.IsHidden(sel))
                {
                    dc.DrawRectangle(null, LockedPen, r);
                }
                else
                {
                    dc.DrawRectangle(null, SelectDark, r);
                    dc.DrawRectangle(null, SelectPen, r);
                    if (sel is not BitmapElement)
                    {
                        foreach (var hp in HandlePoints(r))
                        {
                            DrawHandle(dc, hp);
                        }
                    }
                }
            }
        }

        if (vm.PendingBox is { } pb && pb.W > 0)
        {
            dc.DrawRectangle(null, PendingPen, new Rect(ToScreen(pb.X, pb.Y), new Size(pb.W * _zoom, pb.H * _zoom)));
        }

        dc.Pop();
    }

    private static void DrawHandle(DrawingContext dc, Point c) =>
        dc.DrawRectangle(Theme.Yellow, HandlePen, new Rect(c.X - HandleSize / 2, c.Y - HandleSize / 2, HandleSize, HandleSize));

    private Point ToScreen(double x, double y) => new(_origin.X + x * _zoom, _origin.Y + y * _zoom);

    private Point ToDesign(Point p) => new((p.X - _origin.X) / _zoom, (p.Y - _origin.Y) / _zoom);

    private Rect BoxOnScreen(Element e)
    {
        var (x, y, w, h) = e.Bounds;
        return new Rect(ToScreen(x, y), new Size(Math.Max(1, w) * _zoom, Math.Max(1, h) * _zoom));
    }

    /// <summary>The 8 handles in <see cref="Handle"/> order (clockwise from the top left).</summary>
    private static Point[] HandlePoints(Rect r) =>
    [
        r.TopLeft, new(r.Left + r.Width / 2, r.Top), r.TopRight, new(r.Right, r.Top + r.Height / 2),
        r.BottomRight, new(r.Left + r.Width / 2, r.Bottom), r.BottomLeft, new(r.Left, r.Top + r.Height / 2),
    ];

    private Handle HandleAt(Point p)
    {
        if (_vm?.Selected is not { Locked: false } sel || _vm.Tool != Tool.Select || _vm.IsHidden(sel))
        {
            return Handle.None;
        }

        bool Near(Point c) => Math.Abs(c.X - p.X) <= HandleSize / 2 + 2 && Math.Abs(c.Y - p.Y) <= HandleSize / 2 + 2;
        if (sel is LineElement l)
        {
            if (Near(ToScreen(l.X2 + 0.5, l.Y2 + 0.5)))
            {
                return Handle.End;
            }

            return Near(ToScreen(l.X1 + 0.5, l.Y1 + 0.5)) ? Handle.Start : Handle.None;
        }

        if (sel is BitmapElement)
        {
            return Handle.None;
        }

        var pts = HandlePoints(BoxOnScreen(sel));
        for (int i = 0; i < pts.Length; i++)
        {
            if (Near(pts[i]))
            {
                return (Handle)i;
            }
        }

        return Handle.None;
    }

    // ---------------------------------------------------------------- mouse

    protected override void OnMouseLeftButtonDown(MouseButtonEventArgs e)
    {
        base.OnMouseLeftButtonDown(e);
        if (!IsEditor)
        {
            return;
        }

        Focus();
        var p = e.GetPosition(this);
        var d = ToDesign(p);
        if (e.ClickCount == 2 && _vm!.Tool == Tool.Select && _vm.Selected is TextElement)
        {
            _vm.FocusText();
            e.Handled = true;
            return;
        }

        CaptureMouse();
        _vm!.PointerDown(d.X, d.Y, HandleAt(p), Keyboard.Modifiers.HasFlag(ModifierKeys.Shift));
        e.Handled = true;
    }

    protected override void OnMouseMove(MouseEventArgs e)
    {
        base.OnMouseMove(e);
        if (!IsEditor)
        {
            return;
        }

        var p = e.GetPosition(this);
        var d = ToDesign(p);
        _vm!.PointerMove(d.X, d.Y, Keyboard.Modifiers.HasFlag(ModifierKeys.Shift));
        Cursor = CursorFor(p, d);
    }

    protected override void OnMouseLeftButtonUp(MouseButtonEventArgs e)
    {
        base.OnMouseLeftButtonUp(e);
        if (!IsEditor || !IsMouseCaptured)
        {
            return;
        }

        ReleaseMouseCapture();
        var d = ToDesign(e.GetPosition(this));
        _vm!.PointerUp(d.X, d.Y);
        e.Handled = true;
    }

    protected override void OnMouseLeave(MouseEventArgs e)
    {
        base.OnMouseLeave(e);
        if (IsEditor && !IsMouseCaptured)
        {
            _vm!.PointerMove(-1, -1, false);
        }
    }

    private Cursor CursorFor(Point p, Point d)
    {
        var vm = _vm!;
        switch (vm.Tool)
        {
            case Tool.Select:
                switch (HandleAt(p))
                {
                    case Handle.TopLeft or Handle.BottomRight: return Cursors.SizeNWSE;
                    case Handle.TopRight or Handle.BottomLeft: return Cursors.SizeNESW;
                    case Handle.Top or Handle.Bottom: return Cursors.SizeNS;
                    case Handle.Left or Handle.Right: return Cursors.SizeWE;
                    case Handle.Start or Handle.End: return Cursors.SizeAll;
                }

                return vm.HitTest(d.X, d.Y) is { } hit && hit == vm.Selected ? Cursors.SizeAll : Cursors.Arrow;
            case Tool.Text:
                return Cursors.IBeam;
            case Tool.Fill or Tool.Pen or Tool.Eraser:
                return Cursors.Pen;
            default:
                return Cursors.Cross;
        }
    }

    private static T Freeze<T>(T f) where T : Freezable
    {
        f.Freeze();
        return f;
    }
}
