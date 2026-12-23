using System.Collections.ObjectModel;
using System.Globalization;
using EPaperTags.Core.Designs;

namespace TagStudio.ViewModels;

public sealed partial class MainViewModel
{
    public ObservableCollection<PropertyRow> Rows { get; } = [];
    public ObservableCollection<ValueRow> ValueRows { get; } = [];

    private static readonly CultureInfo Inv = CultureInfo.InvariantCulture;

    /// <summary>The element the rows were built for (null: the design's rows). Rows read and write their element with
    /// casts, so they must never see another one.</summary>
    private Element? _rowsFor;

    // ---------------------------------------------------------------- rows

    /// <summary>Builds the PROPERTIES rows for the selection (or the design when nothing is selected).</summary>
    private void BuildRows()
    {
        Rows.Clear();
        var e = _selected;
        _rowsFor = e;
        if (e is null)
        {
            BuildDesignRows();
            return;
        }

        if (e is BoxElement)
        {
            IntRow("x", "X", b => ((BoxElement)b).X, (b, v) => ((BoxElement)b).X = v);
            IntRow("y", "Y", b => ((BoxElement)b).Y, (b, v) => ((BoxElement)b).Y = v);
            if (e is not BitmapElement)
            {
                IntRow("w", "WIDTH", b => ((BoxElement)b).W, (b, v) => ((BoxElement)b).W = Math.Max(1, v));
                IntRow("h", "HEIGHT", b => ((BoxElement)b).H, (b, v) => ((BoxElement)b).H = Math.Max(1, v));
            }
        }

        switch (e)
        {
            case TextElement:
                Add(new PropertyRow
                {
                    Key = "text", Label = "TEXT", Kind = RowKind.MultiText,
                    ToolTip = "Enter for a new line. {key} is replaced by a value (VALUES panel, or another program); {{ and }} write braces.",
                    Apply = r => Set(r, t => ((TextElement)t).Text = r.Text, structureAfter: true),
                });
                ChoiceRow("font", "FONT", Choices.Fonts, t => Name(((TextElement)t).Font),
                    (t, v) => ((TextElement)t).Font = v switch { "tech" => FontFace.Tech, "mech" => FontFace.Mech, _ => FontFace.Sans },
                    "sans = Barlow Semi Condensed, tech = Chakra Petch, mech = the house stroke font (capitals)");
                BoolRow("bold", "BOLD", t => ((TextElement)t).Bold, (t, v) => ((TextElement)t).Bold = v);
                IntRow("size", "SIZE", t => ((TextElement)t).Size, (t, v) => ((TextElement)t).Size = Math.Clamp(v, 4, 400), "em size in pixels; capitals are 0.7 of it");
                ChoiceRow("color", "COLOR", Choices.Paints, t => DesignJson.Name(((TextElement)t).Color), (t, v) => ((TextElement)t).Color = ParsePaint(v));
                ChoiceRow("align", "ALIGN", Choices.Aligns, t => ((TextElement)t).Align.ToString().ToLowerInvariant(),
                    (t, v) => ((TextElement)t).Align = Enum.Parse<HAlign>(v, true));
                ChoiceRow("valign", "V-ALIGN", Choices.VAligns, t => ((TextElement)t).VAlign.ToString().ToLowerInvariant(),
                    (t, v) => ((TextElement)t).VAlign = Enum.Parse<VAlign>(v, true));
                BoolRow("wrap", "WRAP", t => ((TextElement)t).Wrap, (t, v) => ((TextElement)t).Wrap = v, "break lines between words to fit the width");
                BoolRow("fit", "FIT", t => ((TextElement)t).Fit, (t, v) => ((TextElement)t).Fit = v, "shrink the size until the text fits the box (down to 6 px)");
                NumberRow("lineSpacing", "LINE SPACING", t => ((TextElement)t).LineSpacing, (t, v) => ((TextElement)t).LineSpacing = Math.Clamp(v, 0.5, 4));
                break;

            case RectElement:
                ChoiceRow("fill", "FILL", Choices.Paints, r => DesignJson.Name(((RectElement)r).Fill), (r, v) => ((RectElement)r).Fill = ParsePaint(v));
                ChoiceRow("stroke", "STROKE", Choices.Paints, r => DesignJson.Name(((RectElement)r).Stroke), (r, v) => ((RectElement)r).Stroke = ParsePaint(v));
                IntRow("strokeWidth", "STROKE WIDTH", r => ((RectElement)r).StrokeWidth, (r, v) => ((RectElement)r).StrokeWidth = Math.Max(0, v));
                IntRow("cut", "45° CUT", r => ((RectElement)r).Cut, (r, v) => ((RectElement)r).Cut = Math.Max(0, v), "corner cut in pixels (the mech look)");
                break;

            case EllipseElement:
                ChoiceRow("fill", "FILL", Choices.Paints, r => DesignJson.Name(((EllipseElement)r).Fill), (r, v) => ((EllipseElement)r).Fill = ParsePaint(v));
                ChoiceRow("stroke", "STROKE", Choices.Paints, r => DesignJson.Name(((EllipseElement)r).Stroke), (r, v) => ((EllipseElement)r).Stroke = ParsePaint(v));
                IntRow("strokeWidth", "STROKE WIDTH", r => ((EllipseElement)r).StrokeWidth, (r, v) => ((EllipseElement)r).StrokeWidth = Math.Max(0, v));
                break;

            case LineElement:
                IntRow("x1", "X1", l => ((LineElement)l).X1, (l, v) => ((LineElement)l).X1 = v);
                IntRow("y1", "Y1", l => ((LineElement)l).Y1, (l, v) => ((LineElement)l).Y1 = v);
                IntRow("x2", "X2", l => ((LineElement)l).X2, (l, v) => ((LineElement)l).X2 = v);
                IntRow("y2", "Y2", l => ((LineElement)l).Y2, (l, v) => ((LineElement)l).Y2 = v);
                ChoiceRow("stroke", "COLOR", Choices.Paints, l => DesignJson.Name(((LineElement)l).Stroke), (l, v) => ((LineElement)l).Stroke = ParsePaint(v));
                IntRow("strokeWidth", "WIDTH", l => ((LineElement)l).StrokeWidth, (l, v) => ((LineElement)l).StrokeWidth = Math.Max(1, v));
                break;

            case ImageElement im:
                ChoiceRow("fit", "FIT", Choices.Fits, i => ((ImageElement)i).Fit.ToString().ToLowerInvariant(),
                    (i, v) => ((ImageElement)i).Fit = Enum.Parse<ImageFit>(v, true), "contain: whole picture · cover: fill the box · stretch: both sides");
                BoolRow("dither", "DITHER", i => ((ImageElement)i).Dither, (i, v) => ((ImageElement)i).Dither = v, "Floyd-Steinberg on the greys");
                IntRow("threshold", "THRESHOLD", i => ((ImageElement)i).Threshold, (i, v) => ((ImageElement)i).Threshold = Math.Clamp(v, 0, 255), "luminance above it is white (128)");
                BoolRow("red", "RED", i => ((ImageElement)i).Red, (i, v) => ((ImageElement)i).Red = v, "red parts (R > 170, G < 170) stay red on a tag with red");
                BoolRow("yellow", "YELLOW", i => ((ImageElement)i).Yellow, (i, v) => ((ImageElement)i).Yellow = v, "yellow parts (R > 170, G > 170, B < 128) stay yellow on a tag with yellow");
                BoolRow("invert", "INVERT", i => ((ImageElement)i).Invert, (i, v) => ((ImageElement)i).Invert = v);
                IntRow("brightness", "BRIGHTNESS", i => ((ImageElement)i).Brightness, (i, v) => ((ImageElement)i).Brightness = Math.Clamp(v, -100, 100), "−100 … 100");
                IntRow("contrast", "CONTRAST", i => ((ImageElement)i).Contrast, (i, v) => ((ImageElement)i).Contrast = Math.Clamp(v, -100, 100), "−100 … 100");
                Add(new PropertyRow { Key = "info", Label = "FILE", Kind = RowKind.Info, ToolTip = "the original picture, kept in the design" });
                Rows[^1].Load(text: $"{im.Source.Length / 1024.0:0.#} KiB" + (_decoder.Decode(im.Source) is { } img ? $", {img.Width}×{img.Height}" : ", not decodable"));
                break;

            case BarElement:
                Add(new PropertyRow
                {
                    Key = "value", Label = "VALUE", Kind = RowKind.Text,
                    ToolTip = "a number, or a placeholder such as {percent} filled in later",
                    Apply = r => Set(r, b => ((BarElement)b).Value = r.Text, structureAfter: true),
                });
                NumberRow("max", "MAX", b => ((BarElement)b).Max, (b, v) => ((BarElement)b).Max = v);
                ChoiceRow("fill", "FILL", Choices.Paints, b => DesignJson.Name(((BarElement)b).Fill), (b, v) => ((BarElement)b).Fill = ParsePaint(v));
                ChoiceRow("stroke", "FRAME", Choices.Paints, b => DesignJson.Name(((BarElement)b).Stroke), (b, v) => ((BarElement)b).Stroke = ParsePaint(v));
                IntRow("strokeWidth", "FRAME WIDTH", b => ((BarElement)b).StrokeWidth, (b, v) => ((BarElement)b).StrokeWidth = Math.Max(0, v));
                break;

            case BitmapElement bm:
                Add(new PropertyRow { Key = "info", Label = "PIXELS", Kind = RowKind.Info });
                Rows[^1].Load(text: $"{bm.W}×{bm.H}, drawn 1:1" + (bm.Id == PaintId ? " (the paint layer)" : ""));
                break;
        }

        Add(new PropertyRow
        {
            Key = "id", Label = "ID", Kind = RowKind.Text, ToolTip = "a name for the element (other programs can find it by this id)",
            Apply = r => Set(r, x => x.Id = r.Text.Trim(), structureAfter: true),
        });
        Add(new PropertyRow
        {
            Key = "showIf", Label = "SHOW IF", Kind = RowKind.Text,
            ToolTip = "a placeholder key: drawn only when its value is set and not empty, 0, false, no or off",
            Apply = r => Set(r, x => x.ShowIf = r.Text.Trim().Trim('{', '}'), structureAfter: true),
        });
        RefreshRowValues();
    }

    private void BuildDesignRows()
    {
        Add(new PropertyRow { Key = "name", Label = "NAME", Kind = RowKind.Text, Apply = r => SetDesign(r, () => _design.Name = r.Text) });
        Add(new PropertyRow
        {
            Key = "width", Label = "WIDTH", Kind = RowKind.Int, ToolTip = "the drawing size; FIT TO TAG scales the elements too",
            Apply = r => SetDesign(r, () => _design.Width = Math.Clamp(ParseInt(r.Text)!.Value, 1, Design.MaxSize), resize: true, valid: ParseInt(r.Text) is not null),
        });
        Add(new PropertyRow
        {
            Key = "height", Label = "HEIGHT", Kind = RowKind.Int,
            Apply = r => SetDesign(r, () => _design.Height = Math.Clamp(ParseInt(r.Text)!.Value, 1, Design.MaxSize), resize: true, valid: ParseInt(r.Text) is not null),
        });
        Add(new PropertyRow
        {
            Key = "background", Label = "BACKGROUND", Kind = RowKind.Choice, Options = Choices.Inks,
            Apply = r => SetDesign(r, () => _design.Background = ParsePaint(r.Choice!)),
        });
        Add(new PropertyRow
        {
            Key = "tag", Label = "MADE FOR", Kind = RowKind.Text, ToolTip = "the tag the design was made for (its name); informative",
            Apply = r => SetDesign(r, () => _design.Tag = r.Text.Trim()),
        });
        RefreshRowValues();
    }

    /// <summary>Writes the selection's current values into the rows (after a drag, a nudge, an undo).</summary>
    private void RefreshRowValues()
    {
        var e = _selected;
        if (!ReferenceEquals(e, _rowsFor))
        {
            // the selection changed under the rows (a shape tool selects its new element at the press): rows of a
            // rectangle would read an ellipse as a rectangle and throw
            BuildRows();
            return;
        }

        foreach (var r in Rows)
        {
            if (e is null)
            {
                switch (r.Key)
                {
                    case "name": r.Load(text: _design.Name); break;
                    case "width": r.Load(text: _design.Width.ToString(Inv)); break;
                    case "height": r.Load(text: _design.Height.ToString(Inv)); break;
                    case "background": r.Load(choice: DesignJson.Name(_design.Background)); break;
                    case "tag": r.Load(text: _design.Tag); break;
                }

                continue;
            }

            if (r.Read is { } read)
            {
                read(r, e);
                continue;
            }

            switch (r.Key)
            {
                case "text" when e is TextElement t:
                    r.Load(text: t.Text);
                    break;
                case "value" when e is BarElement b:
                    r.Load(text: b.Value);
                    break;
                case "id":
                    r.Load(text: e.Id);
                    break;
                case "showIf":
                    r.Load(text: e.ShowIf);
                    break;
            }
        }
    }

    // ---------------------------------------------------------------- row factories

    private void Add(PropertyRow r) => Rows.Add(r);

    private void IntRow(string key, string label, Func<Element, int> get, Action<Element, int> set, string tip = "")
    {
        Rows.Add(new PropertyRow
        {
            Key = key, Label = label, Kind = RowKind.Int, ToolTip = tip,
            Apply = r => ParseInt(r.Text) is int v && Set(r, e => set(e, v)),
            Read = (r, e) => r.Load(text: get(e).ToString(Inv)),
        });
    }

    private void NumberRow(string key, string label, Func<Element, double> get, Action<Element, double> set, string tip = "")
    {
        Rows.Add(new PropertyRow
        {
            Key = key, Label = label, Kind = RowKind.Number, ToolTip = tip,
            Apply = r => ParseDouble(r.Text) is double v && Set(r, e => set(e, v)),
            Read = (r, e) => r.Load(text: get(e).ToString("0.###", Inv)),
        });
    }

    private void BoolRow(string key, string label, Func<Element, bool> get, Action<Element, bool> set, string tip = "")
    {
        Rows.Add(new PropertyRow
        {
            Key = key, Label = label, Kind = RowKind.Bool, ToolTip = tip,
            Apply = r => Set(r, e => set(e, r.Flag)),
            Read = (r, e) => r.Load(flag: get(e)),
        });
    }

    private void ChoiceRow(string key, string label, IReadOnlyList<string> options, Func<Element, string> get, Action<Element, string> set,
        string tip = "")
    {
        Rows.Add(new PropertyRow
        {
            Key = key, Label = label, Kind = RowKind.Choice, Options = options, ToolTip = tip,
            Apply = r => Set(r, e => set(e, r.Choice!)),
            Read = (r, e) => r.Load(choice: get(e)),
        });
    }

    /// <summary>Applies a row's change to the selection: one undo step per field while typing.</summary>
    private bool Set(PropertyRow r, Action<Element> apply, bool structureAfter = false)
    {
        // a row writes to the element it was built for (a field that commits on focus loss may do it after the
        // selection moved on), and only while that element is still in the design
        if (_rowsFor is not { } e || !_design.Elements.Contains(e))
        {
            return false;
        }

        PushUndo("row:" + r.Key + ":" + _design.Elements.IndexOf(e));
        apply(e);
        Changed(structure: structureAfter, dirty: true);
        return true;
    }

    private bool SetDesign(PropertyRow r, Action apply, bool resize = false, bool valid = true)
    {
        if (!valid)
        {
            return false;
        }

        PushUndo("design:" + r.Key);
        apply();
        if (resize)
        {
            _hidden.Clear();
        }

        Changed(structure: true, dirty: true);
        return true;
    }

    private static int? ParseInt(string s) =>
        int.TryParse(s.Trim(), NumberStyles.Integer, Inv, out int v) ? v : null;

    private static double? ParseDouble(string s) =>
        double.TryParse(s.Trim().Replace(',', '.'), NumberStyles.Float, Inv, out double v) && double.IsFinite(v) ? v : null;

    private static Paint ParsePaint(string s) => s switch
    {
        "white" => Paint.White,
        "black" => Paint.Black,
        "red" => Paint.Red,
        "yellow" => Paint.Yellow,
        _ => Paint.None,
    };

    private static string Name(FontFace f) => f switch { FontFace.Tech => "tech", FontFace.Mech => "mech", _ => "sans" };

    // ---------------------------------------------------------------- values

    /// <summary>The VALUES panel: one row per placeholder key the design uses, with its sample value.</summary>
    private void RefreshValues()
    {
        var keys = _design.PlaceholderKeys();
        if (ValueRows.Select(v => v.Key).SequenceEqual(keys))
        {
            return;
        }

        ValueRows.Clear();
        foreach (string k in keys)
        {
            ValueRows.Add(new ValueRow(k, _design.Values.TryGetValue(k, out var v) ? v : "", SetValue));
        }

        OnPropertyChanged(nameof(HasValues));
    }

    public bool HasValues => ValueRows.Count > 0;

    private void SetValue(string key, string value)
    {
        PushUndo("value:" + key);
        _design.Values[key] = value;
        Changed(dirty: true);
    }
}
