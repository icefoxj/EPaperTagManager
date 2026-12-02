using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace EPaperTags.Core.Designs;

/// <summary>
/// A drawing for a tag as a list of elements: the <c>.eptag</c> format of docs/design.md §5, shared with the C++
/// library and the CardputerZero app.
/// </summary>
public sealed partial class Design
{
    public const string FormatName = "eptag-design";
    public const int FormatVersion = 1;
    public const int MaxSize = 1024;

    public int Width { get; set; } = 296;
    public int Height { get; set; } = 128;

    /// <summary>White, black or red (never <see cref="Paint.None"/>).</summary>
    public Paint Background { get; set; } = Paint.White;

    /// <summary>The tag the design was made for (its advertised name), or empty.</summary>
    public string Tag { get; set; } = "";

    public string Name { get; set; } = "";

    /// <summary>Sample values of the placeholders, used when the caller gives none for a key.</summary>
    public OrderedDictionary<string, string> Values { get; set; } = [];

    public List<Element> Elements { get; set; } = [];

    /// <summary>What reading the file skipped (unknown element types).</summary>
    public List<string> Warnings { get; } = [];

    public Design()
    {
    }

    public Design(int width, int height, Paint background = Paint.White)
    {
        Width = width;
        Height = height;
        Background = background;
    }

    public Design Clone()
    {
        var copy = new Design(Width, Height, Background) { Tag = Tag, Name = Name };
        foreach (var (k, v) in Values)
        {
            copy.Values[k] = v;
        }

        copy.Elements.AddRange(Elements.Select(e => e.Clone()));
        return copy;
    }

    public Element? Find(string id) => Elements.FirstOrDefault(e => e.Id == id);

    public T? Find<T>(string id) where T : Element => Elements.OfType<T>().FirstOrDefault(e => e.Id == id);

    // ---------------------------------------------------------------- placeholders (§6.8)

    /// <summary>A value: the caller's, else the design's sample value, else null.</summary>
    public string? Lookup(string key, IReadOnlyDictionary<string, string>? given)
    {
        if (given is not null && given.TryGetValue(key, out var v))
        {
            return v;
        }

        return Values.TryGetValue(key, out var s) ? s : null;
    }

    /// <summary>
    /// Fills in the placeholders, left to right: <c>{{</c> → <c>{</c>, <c>}}</c> → <c>}</c>, <c>{key}</c> → its value; a
    /// key with no value, and a <c>{</c> with no <c>}</c> after it, are copied as they are.
    /// </summary>
    public string Substitute(string text, IReadOnlyDictionary<string, string>? given)
    {
        if (text.IndexOfAny(['{', '}']) < 0)
        {
            return text;
        }

        var sb = new StringBuilder(text.Length + 16);
        int i = 0;
        while (i < text.Length)
        {
            char ch = text[i];
            if (ch == '{' && i + 1 < text.Length && text[i + 1] == '{')
            {
                sb.Append('{');
                i += 2;
            }
            else if (ch == '}' && i + 1 < text.Length && text[i + 1] == '}')
            {
                sb.Append('}');
                i += 2;
            }
            else if (ch == '{')
            {
                int end = text.IndexOf('}', i + 1);
                if (end < 0)
                {
                    sb.Append(text, i, text.Length - i);
                    break;
                }

                string key = text.Substring(i + 1, end - i - 1);
                string? value = Lookup(key, given);
                if (value is null)
                {
                    sb.Append(text, i, end - i + 1);
                }
                else
                {
                    sb.Append(value);
                }

                i = end + 1;
            }
            else
            {
                sb.Append(ch);
                i++;
            }
        }

        return sb.ToString();
    }

    /// <summary>
    /// <c>showIf</c>: drawn when the key is empty, or when its value is set and, trimmed, is not empty, <c>0</c>,
    /// <c>false</c>, <c>no</c> or <c>off</c> (case ignored).
    /// </summary>
    public bool IsShown(Element e, IReadOnlyDictionary<string, string>? given)
    {
        if (string.IsNullOrEmpty(e.ShowIf))
        {
            return true;
        }

        string? v = Lookup(e.ShowIf, given);
        if (v is null)
        {
            return false;
        }

        v = TrimAscii(v);
        return v.Length != 0
               && v != "0"
               && !v.Equals("false", StringComparison.OrdinalIgnoreCase)
               && !v.Equals("no", StringComparison.OrdinalIgnoreCase)
               && !v.Equals("off", StringComparison.OrdinalIgnoreCase);
    }

    /// <summary>The placeholder keys the texts, bars and showIfs use, in order of appearance.</summary>
    public List<string> PlaceholderKeys()
    {
        var keys = new List<string>();
        void Add(string k)
        {
            if (k.Length > 0 && !keys.Contains(k))
            {
                keys.Add(k);
            }
        }

        foreach (var e in Elements)
        {
            string? text = e switch
            {
                TextElement t => t.Text,
                BarElement b => b.Value,
                _ => null,
            };
            if (text is not null)
            {
                foreach (string k in KeysIn(text))
                {
                    Add(k);
                }
            }

            Add(e.ShowIf);
        }

        foreach (string k in Values.Keys)
        {
            Add(k);
        }

        return keys;
    }

    /// <summary>The keys of the placeholders in a text, scanned like <see cref="Substitute"/>.</summary>
    public static IEnumerable<string> KeysIn(string text)
    {
        int i = 0;
        while (i < text.Length)
        {
            char ch = text[i];
            if ((ch == '{' || ch == '}') && i + 1 < text.Length && text[i + 1] == ch)
            {
                i += 2;
            }
            else if (ch == '{')
            {
                int end = text.IndexOf('}', i + 1);
                if (end < 0)
                {
                    yield break;
                }

                yield return text.Substring(i + 1, end - i - 1);
                i = end + 1;
            }
            else
            {
                i++;
            }
        }
    }

    /// <summary>
    /// A bar's value as a number (§6.8): trimmed, <c>,</c> read as <c>.</c>, and the whole text must be a decimal
    /// number (sign, digits, optional fraction with digits, optional exponent); anything else is 0.
    /// </summary>
    public static double ParseNumber(string text)
    {
        string t = TrimAscii(text).Replace(',', '.');
        if (!NumberPattern().IsMatch(t))
        {
            return 0;
        }

        return double.Parse(t, NumberStyles.Float, CultureInfo.InvariantCulture);
    }

    [GeneratedRegex(@"^[+-]?[0-9]+(\.[0-9]+)?([eE][+-]?[0-9]+)?$", RegexOptions.CultureInvariant)]
    private static partial Regex NumberPattern();

    /// <summary>Trims spaces, tabs, CR and LF (what both libraries trim).</summary>
    public static string TrimAscii(string s) => s.Trim(' ', '\t', '\r', '\n');

    // ---------------------------------------------------------------- scaling (§5, §6.10)

    /// <summary>
    /// A copy for another size: x and widths times newWidth / Width, y and heights times newHeight / Height
    /// (rounded half up), font sizes, stroke widths and cuts times the smaller ratio (at least 1; 0 stays 0).
    /// Bitmaps are resampled to their new size by nearest neighbour.
    /// </summary>
    public Design ScaleTo(int newWidth, int newHeight)
    {
        var d = Clone();
        if (newWidth == Width && newHeight == Height)
        {
            return d;
        }

        double sx = newWidth / (double)Width;
        double sy = newHeight / (double)Height;
        double m = Math.Min(sx, sy);
        int X(int v) => (int)Math.Floor(v * sx + 0.5);
        int Y(int v) => (int)Math.Floor(v * sy + 0.5);
        int M(int v) => v == 0 ? 0 : Math.Max(1, (int)Math.Floor(v * m + 0.5));

        d.Width = newWidth;
        d.Height = newHeight;
        foreach (var e in d.Elements)
        {
            switch (e)
            {
                case LineElement l:
                    l.X1 = X(l.X1);
                    l.X2 = X(l.X2);
                    l.Y1 = Y(l.Y1);
                    l.Y2 = Y(l.Y2);
                    l.StrokeWidth = M(l.StrokeWidth);
                    break;
                case BitmapElement b:
                {
                    int ow = b.W, oh = b.H;
                    var source = (BitmapElement)b.Clone();
                    b.X = X(b.X);
                    b.Y = Y(b.Y);
                    b.W = X(ow);
                    b.H = Y(oh);
                    b.Reset();
                    for (int j = 0; j < b.H; j++)
                    {
                        for (int i = 0; i < b.W; i++)
                        {
                            b[i, j] = source[i * ow / b.W, j * oh / b.H];
                        }
                    }

                    break;
                }

                case BoxElement box:
                    box.X = X(box.X);
                    box.Y = Y(box.Y);
                    box.W = X(box.W);
                    box.H = Y(box.H);
                    switch (box)
                    {
                        case RectElement r:
                            r.StrokeWidth = M(r.StrokeWidth);
                            r.Cut = M(r.Cut);
                            break;
                        case EllipseElement el:
                            el.StrokeWidth = M(el.StrokeWidth);
                            break;
                        case TextElement t:
                            t.Size = Math.Max(1, (int)Math.Floor(t.Size * m + 0.5));
                            break;
                        case BarElement bar:
                            bar.StrokeWidth = M(bar.StrokeWidth);
                            break;
                    }

                    break;
            }
        }

        return d;
    }
}
