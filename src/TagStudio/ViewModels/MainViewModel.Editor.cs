using System.Collections.ObjectModel;
using CommunityToolkit.Mvvm.Input;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;

namespace TagStudio.ViewModels;

public enum Tool
{
    Select,
    Text,
    Rect,
    Ellipse,
    Line,
    Pen,
    Fill,
    Eraser,
    Image,
}

/// <summary>A selection handle: the 8 of a box (clockwise from the top left) or the 2 ends of a line.</summary>
public enum Handle
{
    None = -1,
    TopLeft,
    Top,
    TopRight,
    Right,
    BottomRight,
    Bottom,
    BottomLeft,
    Left,
    Start,
    End,
}

public sealed partial class MainViewModel
{
    public const string PaintId = "paint";

    private readonly HashSet<Element> _hidden = [];
    private Element? _selected;
    private Tool _tool = Tool.Select;
    private Ink _ink = Ink.Black;
    private int _penSize = 1;
    private string _cursorText = "";

    // the gesture in progress
    private enum Drag
    {
        None,
        Move,
        Resize,
        Create,
        Paint,
    }

    private Drag _drag;
    private Handle _dragHandle = Handle.None;
    private int _startX, _startY, _lastX, _lastY;
    private (int X, int Y, int W, int H) _startBox;
    private (int X1, int Y1, int X2, int Y2) _startLine;
    private (int X, int Y, int W, int H)? _pendingImageBox;

    public ObservableCollection<ElementRow> ElementRows { get; } = [];

    public RelayCommand<string> ToolCommand { get; private set; } = null!;
    public RelayCommand<string> InkCommand { get; private set; } = null!;
    public RelayCommand DeleteCommand { get; private set; } = null!;
    public RelayCommand DuplicateCommand { get; private set; } = null!;
    public RelayCommand MoveUpCommand { get; private set; } = null!;
    public RelayCommand MoveDownCommand { get; private set; } = null!;
    public RelayCommand ToggleLockCommand { get; private set; } = null!;
    public RelayCommand ToggleHiddenCommand { get; private set; } = null!;
    public RelayCommand ClearPaintCommand { get; private set; } = null!;

    private void InitEditor()
    {
        ToolCommand = new RelayCommand<string>(t =>
        {
            if (Enum.TryParse<Tool>(t, true, out var tool))
            {
                Tool = tool;
            }
        });
        InkCommand = new RelayCommand<string>(i =>
        {
            if (Enum.TryParse<Ink>(i, true, out var ink))
            {
                CurrentInk = ink;
            }
        });
        DeleteCommand = new RelayCommand(Delete, () => Selected is not null);
        DuplicateCommand = new RelayCommand(Duplicate, () => Selected is not null);
        MoveUpCommand = new RelayCommand(() => Reorder(+1), () => Selected is not null);
        MoveDownCommand = new RelayCommand(() => Reorder(-1), () => Selected is not null);
        ToggleLockCommand = new RelayCommand(ToggleLock, () => Selected is not null);
        ToggleHiddenCommand = new RelayCommand(ToggleHidden, () => Selected is not null);
        ClearPaintCommand = new RelayCommand(ClearPaint);
    }

    // ---------------------------------------------------------------- tool and ink

    public Tool Tool
    {
        get => _tool;
        set
        {
            if (SetProperty(ref _tool, value))
            {
                OnPropertyChanged(nameof(ToolName));
                foreach (var t in Enum.GetNames<Tool>())
                {
                    OnPropertyChanged("Tool" + t);
                }

                OnPropertyChanged(nameof(ToolHint));
            }
        }
    }

    public string ToolName => _tool.ToString().ToUpperInvariant();

    public bool ToolSelect { get => _tool == Tool.Select; set { if (value) Tool = Tool.Select; } }
    public bool ToolText { get => _tool == Tool.Text; set { if (value) Tool = Tool.Text; } }
    public bool ToolRect { get => _tool == Tool.Rect; set { if (value) Tool = Tool.Rect; } }
    public bool ToolEllipse { get => _tool == Tool.Ellipse; set { if (value) Tool = Tool.Ellipse; } }
    public bool ToolLine { get => _tool == Tool.Line; set { if (value) Tool = Tool.Line; } }
    public bool ToolPen { get => _tool == Tool.Pen; set { if (value) Tool = Tool.Pen; } }
    public bool ToolFill { get => _tool == Tool.Fill; set { if (value) Tool = Tool.Fill; } }
    public bool ToolEraser { get => _tool == Tool.Eraser; set { if (value) Tool = Tool.Eraser; } }
    public bool ToolImage { get => _tool == Tool.Image; set { if (value) Tool = Tool.Image; } }

    public string ToolHint => _tool switch
    {
        Tool.Select => "click to select · drag to move · handles resize · arrows nudge 1 px (shift 8)",
        Tool.Text => "drag a box (or click) for a text; type it in PROPERTIES; {key} = a value filled in later",
        Tool.Rect => "drag a rectangle in the ink · shift: square",
        Tool.Ellipse => "drag an ellipse in the ink · shift: circle",
        Tool.Line => "drag a line in the ink · shift: horizontal, vertical or 45°",
        Tool.Pen => "paint pixels in the ink (into the paint layer)",
        Tool.Fill => "fill the area of one colour under the click with the ink (into the paint layer)",
        Tool.Eraser => "erase paint-layer pixels (shapes and texts stay)",
        Tool.Image => "drag a box (or click for the whole tag) and pick a picture",
        _ => "",
    };

    public Ink CurrentInk
    {
        get => _ink;
        set
        {
            if (SetProperty(ref _ink, value))
            {
                OnPropertyChanged(nameof(InkBlack));
                OnPropertyChanged(nameof(InkWhite));
                OnPropertyChanged(nameof(InkRed));
                OnPropertyChanged(nameof(InkYellow));
            }
        }
    }

    public bool InkBlack { get => _ink == Ink.Black; set { if (value) CurrentInk = Ink.Black; } }
    public bool InkWhite { get => _ink == Ink.White; set { if (value) CurrentInk = Ink.White; } }
    public bool InkRed { get => _ink == Ink.Red; set { if (value) CurrentInk = Ink.Red; } }
    public bool InkYellow { get => _ink == Ink.Yellow; set { if (value) CurrentInk = Ink.Yellow; } }

    public int PenSize
    {
        get => _penSize;
        set => SetProperty(ref _penSize, Math.Clamp(value, 1, 16));
    }

    public static IReadOnlyList<int> PenSizes { get; } = [1, 2, 3, 4, 6, 8];

    public string CursorText
    {
        get => _cursorText;
        private set => SetProperty(ref _cursorText, value);
    }

    private Paint InkPaint => _ink.ToPaint();

    // ---------------------------------------------------------------- selection

    public Element? Selected
    {
        get => _selected;
        set
        {
            if (SetProperty(ref _selected, value))
            {
                BuildRows();
                SyncSelectedRow();
                DeleteCommand.NotifyCanExecuteChanged();
                DuplicateCommand.NotifyCanExecuteChanged();
                MoveUpCommand.NotifyCanExecuteChanged();
                MoveDownCommand.NotifyCanExecuteChanged();
                ToggleLockCommand.NotifyCanExecuteChanged();
                ToggleHiddenCommand.NotifyCanExecuteChanged();
                OnPropertyChanged(nameof(SelectionTitle));
                Redraw();
            }
        }
    }

    public string SelectionTitle => _selected is null ? "DESIGN" : _selected.Type.ToUpperInvariant();

    private ElementRow? _selectedRow;
    private bool _syncingRow;

    public ElementRow? SelectedRow
    {
        get => _selectedRow;
        set
        {
            if (SetProperty(ref _selectedRow, value) && !_syncingRow)
            {
                Selected = value?.Element;
            }
        }
    }

    private void SyncSelectedRow()
    {
        _syncingRow = true;
        SelectedRow = ElementRows.FirstOrDefault(r => r.Element == _selected);
        _syncingRow = false;
    }

    public bool IsHidden(Element e) => _hidden.Contains(e);

    private void RefreshElements()
    {
        // the list box clears its selection while the rows are replaced: that must not deselect the element
        _syncingRow = true;
        try
        {
            ElementRows.Clear();
            for (int i = _design.Elements.Count - 1; i >= 0; i--)
            {
                var e = _design.Elements[i];
                ElementRows.Add(new ElementRow(e, i, _hidden.Contains(e)));
            }
        }
        finally
        {
            _syncingRow = false;
        }

        SyncSelectedRow();
    }

    private void RefreshElementLabels()
    {
        // Rows are immutable snapshots: rebuild them when a label may have changed (text edits, showIf).
        RefreshElements();
    }

    // ---------------------------------------------------------------- element operations

    private void Delete()
    {
        if (_selected is null)
        {
            return;
        }

        PushUndo();
        int i = _design.Elements.IndexOf(_selected);
        _design.Elements.Remove(_selected);
        _hidden.Remove(_selected);
        Selected = _design.Elements.Count == 0 ? null : _design.Elements[Math.Clamp(i - 1, 0, _design.Elements.Count - 1)];
        Changed(structure: true, dirty: true);
    }

    private void Duplicate()
    {
        if (_selected is null)
        {
            return;
        }

        PushUndo();
        var copy = _selected.Clone();
        copy.Offset(8, 8);
        copy.Locked = false;
        if (copy.Id == PaintId)
        {
            copy.Id = "paint copy";
        }

        _design.Elements.Insert(_design.Elements.IndexOf(_selected) + 1, copy);
        Selected = copy;
        Changed(structure: true, dirty: true);
    }

    /// <summary>+1 = one step up (drawn later, on top), −1 = one step down.</summary>
    private void Reorder(int step)
    {
        if (_selected is null)
        {
            return;
        }

        int i = _design.Elements.IndexOf(_selected);
        int j = i + step;
        if (j < 0 || j >= _design.Elements.Count)
        {
            return;
        }

        PushUndo();
        (_design.Elements[i], _design.Elements[j]) = (_design.Elements[j], _design.Elements[i]);
        Changed(structure: true, dirty: true);
    }

    private void ToggleLock()
    {
        if (_selected is null)
        {
            return;
        }

        PushUndo();
        _selected.Locked = !_selected.Locked;
        Changed(structure: true, dirty: true);
        BuildRows();
    }

    /// <summary>Hides the element in the editor only (not saved, always sent).</summary>
    private void ToggleHidden()
    {
        if (_selected is null)
        {
            return;
        }

        if (!_hidden.Remove(_selected))
        {
            _hidden.Add(_selected);
        }

        Changed(structure: true);
    }

    private void ClearPaint()
    {
        if (_design.Find<BitmapElement>(PaintId) is not { } paint)
        {
            return;
        }

        PushUndo();
        _design.Elements.Remove(paint);
        if (_selected == paint)
        {
            Selected = null;
        }

        Changed(structure: true, dirty: true);
    }

    /// <summary>Moves the selection by whole pixels (arrow keys).</summary>
    public void Nudge(int dx, int dy)
    {
        if (_selected is null || _selected.Locked)
        {
            return;
        }

        PushUndo("nudge");
        _selected.Offset(dx, dy);
        Changed(dirty: true);
        RefreshRowValues();
    }

    // ---------------------------------------------------------------- canvas gestures (design pixels)

    /// <summary>The topmost unlocked, visible element whose box contains the point.</summary>
    public Element? HitTest(double x, double y)
    {
        for (int i = _design.Elements.Count - 1; i >= 0; i--)
        {
            var e = _design.Elements[i];
            if (e.Locked || _hidden.Contains(e))
            {
                continue;
            }

            if (e is BitmapElement b && b.Id == PaintId)
            {
                // the paint layer is picked only where it has pixels
                if (b[(int)Math.Floor(x) - b.X, (int)Math.Floor(y) - b.Y] == BitmapElement.Transparent)
                {
                    continue;
                }
            }

            var (bx, by, bw, bh) = e.Bounds;
            if (e is LineElement l)
            {
                if (DistanceToSegment(x, y, l.X1 + 0.5, l.Y1 + 0.5, l.X2 + 0.5, l.Y2 + 0.5) <= Math.Max(3, l.StrokeWidth / 2.0 + 2))
                {
                    return e;
                }

                continue;
            }

            if (x >= bx && x < bx + Math.Max(bw, 1) && y >= by && y < by + Math.Max(bh, 1))
            {
                return e;
            }
        }

        return null;
    }

    private static double DistanceToSegment(double px, double py, double ax, double ay, double bx, double by)
    {
        double dx = bx - ax, dy = by - ay;
        double l2 = dx * dx + dy * dy;
        double t = l2 == 0 ? 0 : Math.Clamp(((px - ax) * dx + (py - ay) * dy) / l2, 0, 1);
        double qx = ax + t * dx - px, qy = ay + t * dy - py;
        return Math.Sqrt(qx * qx + qy * qy);
    }

    public void PointerDown(double x, double y, Handle handle, bool shift)
    {
        int px = (int)Math.Floor(x), py = (int)Math.Floor(y);
        _startX = _lastX = px;
        _startY = _lastY = py;
        switch (_tool)
        {
            case Tool.Select:
                if (handle != Handle.None && _selected is not null && !_selected.Locked)
                {
                    PushUndo();
                    _drag = Drag.Resize;
                    _dragHandle = handle;
                    Remember();
                    return;
                }

                Selected = HitTest(x, y);
                if (_selected is not null && !_selected.Locked)
                {
                    PushUndo();
                    _drag = Drag.Move;
                    Remember();
                }

                break;

            case Tool.Text or Tool.Rect or Tool.Ellipse or Tool.Line:
            {
                PushUndo();
                Element e = _tool switch
                {
                    Tool.Text => new TextElement
                    {
                        X = px, Y = py, W = 1, H = 1, Text = "TEXT", Size = 20, Bold = true, Color = InkPaint, VAlign = VAlign.Middle,
                    },
                    Tool.Rect => new RectElement { X = px, Y = py, W = 1, H = 1, Fill = Paint.None, Stroke = InkPaint, StrokeWidth = 2 },
                    Tool.Ellipse => new EllipseElement { X = px, Y = py, W = 1, H = 1, Fill = Paint.None, Stroke = InkPaint, StrokeWidth = 2 },
                    _ => new LineElement { X1 = px, Y1 = py, X2 = px, Y2 = py, Stroke = InkPaint, StrokeWidth = 2 },
                };
                _design.Elements.Add(e);
                _selected = e; // Changed sees the selection moved and builds its rows; the list follows at the release
                _drag = Drag.Create;
                Changed(dirty: true);
                break;
            }

            case Tool.Image:
                _drag = Drag.Create;
                _pendingImageBox = (px, py, 0, 0);
                break;

            case Tool.Pen or Tool.Eraser:
                PushUndo();
                _drag = Drag.Paint;
                PaintAt(px, py, px, py);
                break;

            case Tool.Fill:
                PushUndo();
                FloodFill(px, py);
                break;
        }
    }

    private void Remember()
    {
        if (_selected is LineElement l)
        {
            _startLine = (l.X1, l.Y1, l.X2, l.Y2);
        }

        _startBox = _selected!.Bounds;
    }

    public void PointerMove(double x, double y, bool shift)
    {
        int px = (int)Math.Floor(x), py = (int)Math.Floor(y);
        CursorText = px >= 0 && py >= 0 && px < _design.Width && py < _design.Height ? $"x {px}  y {py}" : "";
        if (_drag == Drag.None || (px == _lastX && py == _lastY))
        {
            return;
        }

        int dx = px - _startX, dy = py - _startY;
        switch (_drag)
        {
            case Drag.Move when _selected is not null:
                _selected.Offset(px - _lastX, py - _lastY);
                break;
            case Drag.Resize when _selected is LineElement line:
                if (_dragHandle == Handle.Start)
                {
                    (line.X1, line.Y1) = Snap(line.X2, line.Y2, _startLine.X1 + dx, _startLine.Y1 + dy, shift);
                }
                else if (_dragHandle == Handle.End)
                {
                    (line.X2, line.Y2) = Snap(line.X1, line.Y1, _startLine.X2 + dx, _startLine.Y2 + dy, shift);
                }

                break;
            case Drag.Resize when _selected is BoxElement box:
                ResizeBox(box, dx, dy);
                break;
            case Drag.Create when _selected is LineElement cl && _tool == Tool.Line:
                (cl.X2, cl.Y2) = Snap(cl.X1, cl.Y1, px, py, shift);
                break;
            case Drag.Create when _selected is BoxElement cb && _tool is Tool.Text or Tool.Rect or Tool.Ellipse:
            {
                var (bx, by, bw, bh) = Span(_startX, _startY, px, py, shift && _tool != Tool.Text);
                (cb.X, cb.Y, cb.W, cb.H) = (bx, by, bw, bh);
                break;
            }

            case Drag.Create when _tool == Tool.Image:
                _pendingImageBox = Span(_startX, _startY, px, py, false);
                break;
            case Drag.Paint:
                PaintAt(_lastX, _lastY, px, py);
                break;
        }

        _lastX = px;
        _lastY = py;
        if (_drag != Drag.Paint)
        {
            Changed(dirty: true);
        }

        RefreshRowValues();
    }

    public void PointerUp(double x, double y)
    {
        var drag = _drag;
        _drag = Drag.None;
        _dragHandle = Handle.None;
        if (drag == Drag.Create)
        {
            if (_tool == Tool.Image)
            {
                var b = _pendingImageBox;
                _pendingImageBox = null;
                Redraw();
                ImportImage(b is { W: >= 4, H: >= 4 } ? b : null);
                Tool = Tool.Select;
                return;
            }

            if (_selected is BoxElement box && (box.W < 4 || box.H < 4))
            {
                // a click: a default size
                (box.W, box.H) = box switch
                {
                    // to the right edge, never negative (a click past the drawing)
                    TextElement => (Math.Max(4, Math.Min(140, _design.Width - box.X)), 26),
                    _ => (40, 24),
                };
            }

            if (_selected is LineElement l && l.X1 == l.X2 && l.Y1 == l.Y2)
            {
                l.X2 = Math.Min(_design.Width - 1, l.X1 + 40);
            }

            var made = _selected;
            _selected = null;
            Selected = made; // builds the rows
            Changed(structure: true, dirty: true);
            if (made is TextElement)
            {
                Tool = Tool.Select;
                FocusTextRequested?.Invoke();
            }

            return;
        }

        if (drag is Drag.Move or Drag.Resize or Drag.Paint)
        {
            Changed(structure: true, dirty: true);
            BuildRows();
        }
    }

    /// <summary>Asks the view to put the caret in the TEXT property (double click on a text).</summary>
    public void FocusText() => FocusTextRequested?.Invoke();

    /// <summary>The (pending) box of the IMAGE tool, drawn by the canvas.</summary>
    public (int X, int Y, int W, int H)? PendingBox => _pendingImageBox;

    private static (int X, int Y, int W, int H) Span(int x0, int y0, int x1, int y1, bool square)
    {
        int w = Math.Abs(x1 - x0) + 1, h = Math.Abs(y1 - y0) + 1;
        if (square)
        {
            w = h = Math.Max(w, h);
        }

        int x = x1 >= x0 ? x0 : x0 - w + 1;
        int y = y1 >= y0 ? y0 : y0 - h + 1;
        return (x, y, w, h);
    }

    /// <summary>With shift, the free end snaps to horizontal, vertical or 45°.</summary>
    private static (int X, int Y) Snap(int ax, int ay, int x, int y, bool shift)
    {
        if (!shift)
        {
            return (x, y);
        }

        int dx = x - ax, dy = y - ay;
        if (Math.Abs(dx) > 2 * Math.Abs(dy))
        {
            return (x, ay);
        }

        if (Math.Abs(dy) > 2 * Math.Abs(dx))
        {
            return (ax, y);
        }

        int d = Math.Max(Math.Abs(dx), Math.Abs(dy));
        return (ax + Math.Sign(dx) * d, ay + Math.Sign(dy) * d);
    }

    private void ResizeBox(BoxElement box, int dx, int dy)
    {
        var (x, y, w, h) = _startBox;
        int l = x, t = y, r = x + w, b = y + h;
        switch (_dragHandle)
        {
            case Handle.TopLeft: l += dx; t += dy; break;
            case Handle.Top: t += dy; break;
            case Handle.TopRight: r += dx; t += dy; break;
            case Handle.Right: r += dx; break;
            case Handle.BottomRight: r += dx; b += dy; break;
            case Handle.Bottom: b += dy; break;
            case Handle.BottomLeft: l += dx; b += dy; break;
            case Handle.Left: l += dx; break;
        }

        if (box is BitmapElement)
        {
            return; // bitmaps keep their pixels 1:1
        }

        if (r - l < 1)
        {
            (l, r) = _dragHandle is Handle.TopLeft or Handle.Left or Handle.BottomLeft ? (r - 1, r) : (l, l + 1);
        }

        if (b - t < 1)
        {
            (t, b) = _dragHandle is Handle.TopLeft or Handle.Top or Handle.TopRight ? (b - 1, b) : (t, t + 1);
        }

        (box.X, box.Y, box.W, box.H) = (l, t, r - l, b - t);
    }

    // ---------------------------------------------------------------- paint layer

    /// <summary>The canvas-sized bitmap element that holds freehand painting (created on first use, on top).</summary>
    private BitmapElement PaintLayer()
    {
        if (_design.Find<BitmapElement>(PaintId) is { } p && p.X == 0 && p.Y == 0 && p.W == _design.Width && p.H == _design.Height)
        {
            return p;
        }

        var layer = new BitmapElement { Id = PaintId, X = 0, Y = 0, W = _design.Width, H = _design.Height };
        layer.Reset();
        if (_design.Find<BitmapElement>(PaintId) is { } old)
        {
            // an old paint layer of another size (the design was scaled): keep its pixels where they fall
            for (int j = 0; j < old.H; j++)
            {
                for (int i = 0; i < old.W; i++)
                {
                    layer[old.X + i, old.Y + j] = old[i, j];
                }
            }

            _design.Elements[_design.Elements.IndexOf(old)] = layer;
        }
        else
        {
            _design.Elements.Add(layer);
        }

        return layer;
    }

    private byte PaintValue => _tool == Tool.Eraser
        ? BitmapElement.Transparent
        : _ink switch
        {
            Ink.White => BitmapElement.White,
            Ink.Red => BitmapElement.Red,
            Ink.Yellow => BitmapElement.Yellow,
            _ => BitmapElement.Black,
        };

    /// <summary>Paints a line of brush squares from (x0, y0) to (x1, y1).</summary>
    private void PaintAt(int x0, int y0, int x1, int y1)
    {
        var layer = PaintLayer();
        byte v = PaintValue;
        int n = Math.Max(Math.Abs(x1 - x0), Math.Abs(y1 - y0));
        int s = _penSize, o = (s - 1) / 2;
        for (int k = 0; k <= n; k++)
        {
            int cx = n == 0 ? x0 : x0 + (int)Math.Round((x1 - x0) * (double)k / n);
            int cy = n == 0 ? y0 : y0 + (int)Math.Round((y1 - y0) * (double)k / n);
            for (int j = 0; j < s; j++)
            {
                for (int i = 0; i < s; i++)
                {
                    layer[cx - o + i, cy - o + j] = v;
                }
            }
        }

        Dirty = true;
        Render();
    }

    /// <summary>Fills the 4-connected area of the rendered colour under the click with the ink, in the paint layer.</summary>
    private void FloodFill(int x, int y)
    {
        var img = Rendered;
        if (x < 0 || y < 0 || x >= img.Width || y >= img.Height)
        {
            return;
        }

        var target = img[x, y];
        if (target == _ink)
        {
            return;
        }

        var layer = PaintLayer();
        byte v = PaintValue;
        var seen = new bool[img.Width * img.Height];
        var stack = new Stack<(int, int)>();
        stack.Push((x, y));
        while (stack.Count > 0)
        {
            var (cx, cy) = stack.Pop();
            if (cx < 0 || cy < 0 || cx >= img.Width || cy >= img.Height)
            {
                continue;
            }

            int i = cy * img.Width + cx;
            if (seen[i] || img.Pixels[i] != target)
            {
                continue;
            }

            seen[i] = true;
            layer[cx, cy] = v;
            stack.Push((cx + 1, cy));
            stack.Push((cx - 1, cy));
            stack.Push((cx, cy + 1));
            stack.Push((cx, cy - 1));
        }

        Changed(structure: true, dirty: true);
    }
}
