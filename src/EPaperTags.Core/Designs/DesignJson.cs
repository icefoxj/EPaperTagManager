using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;

namespace EPaperTags.Core.Designs;

/// <summary>The design file could not be read.</summary>
public sealed class DesignFormatException(string message) : Exception(message);

/// <summary>
/// Reads and writes <c>.eptag</c> files (docs/design.md §5). Numbers read into whole-pixel fields are rounded half up;
/// a field of the wrong kind keeps its default; unknown fields are ignored; an element of an unknown type is skipped
/// with a warning.
/// </summary>
public static class DesignJson
{
    private static readonly JsonDocumentOptions ReadOptions = new()
    {
        AllowTrailingCommas = true,
        CommentHandling = JsonCommentHandling.Skip,
        MaxDepth = 32,
    };

    private static readonly JsonWriterOptions WriteOptions = new()
    {
        Indented = true,
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };

    // ---------------------------------------------------------------- reading

    public static Design Load(string path) => Parse(File.ReadAllText(path, Encoding.UTF8));

    public static Design Parse(string json)
    {
        JsonDocument doc;
        try
        {
            doc = JsonDocument.Parse(json, ReadOptions);
        }
        catch (JsonException ex)
        {
            throw new DesignFormatException($"Not valid JSON: {ex.Message}");
        }

        using (doc)
        {
            var root = doc.RootElement;
            if (root.ValueKind != JsonValueKind.Object)
            {
                throw new DesignFormatException("A design is a JSON object.");
            }

            if (Str(root, "format", "") != Design.FormatName)
            {
                throw new DesignFormatException($"Not a design: \"format\" must be \"{Design.FormatName}\".");
            }

            int version = Int(root, "version", 1);
            if (version > Design.FormatVersion)
            {
                throw new DesignFormatException($"The design is version {version}; this program reads version {Design.FormatVersion}.");
            }

            var d = new Design
            {
                Width = Int(root, "width", 0),
                Height = Int(root, "height", 0),
                Background = PaintOf(root, "background", Paint.White),
                Tag = Str(root, "tag", ""),
                Name = Str(root, "name", ""),
            };
            if (d.Width < 1 || d.Width > Design.MaxSize || d.Height < 1 || d.Height > Design.MaxSize)
            {
                throw new DesignFormatException($"The design's size must be 1 to {Design.MaxSize} pixels each way.");
            }

            if (d.Background == Paint.None)
            {
                d.Background = Paint.White;
            }

            if (root.TryGetProperty("values", out var values) && values.ValueKind == JsonValueKind.Object)
            {
                foreach (var p in values.EnumerateObject())
                {
                    if (p.Value.ValueKind == JsonValueKind.String)
                    {
                        d.Values[p.Name] = p.Value.GetString()!;
                    }
                }
            }

            if (root.TryGetProperty("elements", out var elements) && elements.ValueKind == JsonValueKind.Array)
            {
                int index = 0;
                foreach (var e in elements.EnumerateArray())
                {
                    if (e.ValueKind == JsonValueKind.Object)
                    {
                        var element = ReadElement(e, out string type);
                        if (element is null)
                        {
                            d.Warnings.Add($"Element {index}: unknown type \"{type}\", skipped.");
                        }
                        else
                        {
                            d.Elements.Add(element);
                        }
                    }

                    index++;
                }
            }

            return d;
        }
    }

    private static Element? ReadElement(JsonElement o, out string type)
    {
        type = Str(o, "type", "");
        Element? e = type switch
        {
            "rect" => new RectElement
            {
                Fill = PaintOf(o, "fill", Paint.None),
                Stroke = PaintOf(o, "stroke", Paint.Black),
                StrokeWidth = Int(o, "strokeWidth", 1),
                Cut = Int(o, "cut", 0),
            },
            "ellipse" => new EllipseElement
            {
                Fill = PaintOf(o, "fill", Paint.None),
                Stroke = PaintOf(o, "stroke", Paint.Black),
                StrokeWidth = Int(o, "strokeWidth", 1),
            },
            "line" => new LineElement
            {
                X1 = Int(o, "x1", 0),
                Y1 = Int(o, "y1", 0),
                X2 = Int(o, "x2", 0),
                Y2 = Int(o, "y2", 0),
                Stroke = PaintOf(o, "stroke", Paint.Black),
                StrokeWidth = Int(o, "strokeWidth", 1),
            },
            "text" => new TextElement
            {
                Text = Str(o, "text", ""),
                Font = Str(o, "font", "sans") switch { "tech" => FontFace.Tech, "mech" => FontFace.Mech, _ => FontFace.Sans },
                Bold = Bool(o, "bold", false),
                Size = Int(o, "size", 16),
                Color = PaintOf(o, "color", Paint.Black),
                Align = Str(o, "align", "left") switch { "center" => HAlign.Center, "right" => HAlign.Right, _ => HAlign.Left },
                VAlign = Str(o, "valign", "top") switch { "middle" => VAlign.Middle, "bottom" => VAlign.Bottom, _ => VAlign.Top },
                Wrap = Bool(o, "wrap", false),
                Fit = Bool(o, "fit", false),
                LineSpacing = Num(o, "lineSpacing", 1.0),
            },
            "image" => new ImageElement
            {
                Source = Base64(o, "src"),
                Fit = Str(o, "fit", "contain") switch { "cover" => ImageFit.Cover, "stretch" => ImageFit.Stretch, _ => ImageFit.Contain },
                Dither = Bool(o, "dither", true),
                Threshold = Int(o, "threshold", 128),
                Red = Bool(o, "red", true),
                Yellow = Bool(o, "yellow", true),
                Invert = Bool(o, "invert", false),
                Brightness = Math.Clamp(Int(o, "brightness", 0), -100, 100),
                Contrast = Math.Clamp(Int(o, "contrast", 0), -100, 100),
            },
            "bitmap" => new BitmapElement { Data = Base64(o, "data"), YellowData = Base64(o, "yellow") },
            "bar" => new BarElement
            {
                Value = ValueText(o, "value", "0"),
                Max = Num(o, "max", 100),
                Fill = PaintOf(o, "fill", Paint.Black),
                Stroke = PaintOf(o, "stroke", Paint.Black),
                StrokeWidth = Int(o, "strokeWidth", 1),
            },
            _ => null,
        };
        if (e is null)
        {
            return null;
        }

        if (e is BoxElement box)
        {
            box.X = Int(o, "x", 0);
            box.Y = Int(o, "y", 0);
            box.W = Int(o, "w", 0);
            box.H = Int(o, "h", 0);
        }

        if (e is BitmapElement bmp)
        {
            int need = bmp.Stride * Math.Max(0, bmp.H);
            if (bmp.Data.Length != need)
            {
                var data = new byte[need];
                Array.Copy(bmp.Data, data, Math.Min(need, bmp.Data.Length));
                bmp.Data = data;
            }

            int needYellow = bmp.YellowStride * Math.Max(0, bmp.H);
            if (bmp.YellowData.Length > 0 && bmp.YellowData.Length != needYellow)
            {
                var yellow = new byte[needYellow];
                Array.Copy(bmp.YellowData, yellow, Math.Min(needYellow, bmp.YellowData.Length));
                bmp.YellowData = yellow;
            }
        }

        e.Id = Str(o, "id", "");
        e.ShowIf = Str(o, "showIf", "");
        e.Locked = Bool(o, "locked", false);
        return e;
    }

    private static string Str(JsonElement o, string name, string def) =>
        o.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.String ? v.GetString()! : def;

    /// <summary>A text that may also be written as a number (a bar's value).</summary>
    private static string ValueText(JsonElement o, string name, string def)
    {
        if (!o.TryGetProperty(name, out var v))
        {
            return def;
        }

        return v.ValueKind switch
        {
            JsonValueKind.String => v.GetString()!,
            JsonValueKind.Number => v.GetRawText(),
            _ => def,
        };
    }

    private static bool Bool(JsonElement o, string name, bool def) =>
        o.TryGetProperty(name, out var v) ? v.ValueKind switch
        {
            JsonValueKind.True => true,
            JsonValueKind.False => false,
            _ => def,
        } : def;

    private static double Num(JsonElement o, string name, double def) =>
        o.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.Number ? v.GetDouble() : def;

    /// <summary>A whole number: a JSON number rounded half up, clamped to ±1 000 000.</summary>
    private static int Int(JsonElement o, string name, int def)
    {
        if (!o.TryGetProperty(name, out var v) || v.ValueKind != JsonValueKind.Number)
        {
            return def;
        }

        double d = Math.Floor(v.GetDouble() + 0.5);
        return (int)Math.Clamp(d, -1_000_000, 1_000_000);
    }

    private static Paint PaintOf(JsonElement o, string name, Paint def) => Str(o, name, "") switch
    {
        "white" => Paint.White,
        "black" => Paint.Black,
        "red" => Paint.Red,
        "yellow" => Paint.Yellow,
        "none" => Paint.None,
        _ => def,
    };

    private static byte[] Base64(JsonElement o, string name)
    {
        string s = Str(o, name, "");
        if (s.Length == 0)
        {
            return [];
        }

        try
        {
            return Convert.FromBase64String(s);
        }
        catch (FormatException)
        {
            return [];
        }
    }

    // ---------------------------------------------------------------- writing

    public static void Save(Design d, string path) => File.WriteAllText(path, Write(d), new UTF8Encoding(false));

    public static string Write(Design d)
    {
        using var ms = new MemoryStream();
        using (var w = new Utf8JsonWriter(ms, WriteOptions))
        {
            w.WriteStartObject();
            w.WriteString("format", Design.FormatName);
            w.WriteNumber("version", Design.FormatVersion);
            w.WriteNumber("width", d.Width);
            w.WriteNumber("height", d.Height);
            w.WriteString("background", Name(d.Background == Paint.None ? Paint.White : d.Background));
            if (d.Tag.Length > 0)
            {
                w.WriteString("tag", d.Tag);
            }

            if (d.Name.Length > 0)
            {
                w.WriteString("name", d.Name);
            }

            if (d.Values.Count > 0)
            {
                w.WriteStartObject("values");
                foreach (var (k, v) in d.Values)
                {
                    w.WriteString(k, v);
                }

                w.WriteEndObject();
            }

            w.WriteStartArray("elements");
            foreach (var e in d.Elements)
            {
                WriteElement(w, e);
            }

            w.WriteEndArray();
            w.WriteEndObject();
        }

        return Encoding.UTF8.GetString(ms.ToArray()).Replace("\r\n", "\n") + "\n";
    }

    private static void WriteElement(Utf8JsonWriter w, Element e)
    {
        w.WriteStartObject();
        w.WriteString("type", e.Type);
        if (e.Id.Length > 0)
        {
            w.WriteString("id", e.Id);
        }

        if (e.ShowIf.Length > 0)
        {
            w.WriteString("showIf", e.ShowIf);
        }

        if (e.Locked)
        {
            w.WriteBoolean("locked", true);
        }

        if (e is BoxElement b)
        {
            w.WriteNumber("x", b.X);
            w.WriteNumber("y", b.Y);
            w.WriteNumber("w", b.W);
            w.WriteNumber("h", b.H);
        }

        switch (e)
        {
            case RectElement r:
                w.WriteString("fill", Name(r.Fill));
                w.WriteString("stroke", Name(r.Stroke));
                w.WriteNumber("strokeWidth", r.StrokeWidth);
                w.WriteNumber("cut", r.Cut);
                break;
            case EllipseElement el:
                w.WriteString("fill", Name(el.Fill));
                w.WriteString("stroke", Name(el.Stroke));
                w.WriteNumber("strokeWidth", el.StrokeWidth);
                break;
            case LineElement l:
                w.WriteNumber("x1", l.X1);
                w.WriteNumber("y1", l.Y1);
                w.WriteNumber("x2", l.X2);
                w.WriteNumber("y2", l.Y2);
                w.WriteString("stroke", Name(l.Stroke));
                w.WriteNumber("strokeWidth", l.StrokeWidth);
                break;
            case TextElement t:
                w.WriteString("text", t.Text);
                w.WriteString("font", t.Font switch { FontFace.Tech => "tech", FontFace.Mech => "mech", _ => "sans" });
                w.WriteBoolean("bold", t.Bold);
                w.WriteNumber("size", t.Size);
                w.WriteString("color", Name(t.Color));
                w.WriteString("align", t.Align switch { HAlign.Center => "center", HAlign.Right => "right", _ => "left" });
                w.WriteString("valign", t.VAlign switch { VAlign.Middle => "middle", VAlign.Bottom => "bottom", _ => "top" });
                w.WriteBoolean("wrap", t.Wrap);
                w.WriteBoolean("fit", t.Fit);
                w.WriteNumber("lineSpacing", t.LineSpacing);
                break;
            case ImageElement im:
                w.WriteString("fit", im.Fit switch { ImageFit.Cover => "cover", ImageFit.Stretch => "stretch", _ => "contain" });
                w.WriteBoolean("dither", im.Dither);
                w.WriteNumber("threshold", im.Threshold);
                w.WriteBoolean("red", im.Red);
                w.WriteBoolean("yellow", im.Yellow);
                w.WriteBoolean("invert", im.Invert);
                w.WriteNumber("brightness", im.Brightness);
                w.WriteNumber("contrast", im.Contrast);
                w.WriteString("src", Convert.ToBase64String(im.Source));
                break;
            case BitmapElement bm:
                w.WriteString("data", Convert.ToBase64String(bm.Data));
                if (bm.HasYellow)
                {
                    w.WriteString("yellow", Convert.ToBase64String(bm.YellowData));
                }

                break;
            case BarElement bar:
                w.WriteString("value", bar.Value);
                w.WriteNumber("max", bar.Max);
                w.WriteString("fill", Name(bar.Fill));
                w.WriteString("stroke", Name(bar.Stroke));
                w.WriteNumber("strokeWidth", bar.StrokeWidth);
                break;
        }

        w.WriteEndObject();
    }

    public static string Name(Paint p) => p switch
    {
        Paint.White => "white",
        Paint.Black => "black",
        Paint.Red => "red",
        Paint.Yellow => "yellow",
        _ => "none",
    };
}
