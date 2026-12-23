using EPaperTags.Core.Imaging;

namespace EPaperTags.Core.Designs;

/// <summary>An element's colour: an ink or nothing (docs/design.md §5). Yellow came last, after None.</summary>
public enum Paint : byte
{
    White = 0,
    Black = 1,
    Red = 2,
    None = 3,
    Yellow = 4,
}

public enum FontFace : byte
{
    Sans,
    Tech,
    Mech,
}

public enum HAlign : byte
{
    Left,
    Center,
    Right,
}

public enum VAlign : byte
{
    Top,
    Middle,
    Bottom,
}

public enum ImageFit : byte
{
    Contain,
    Cover,
    Stretch,
}

public static class PaintExtensions
{
    /// <summary>The ink of a paint; null for <see cref="Paint.None"/>.</summary>
    public static Ink? ToInk(this Paint p) => p switch
    {
        Paint.White => Ink.White,
        Paint.Black => Ink.Black,
        Paint.Red => Ink.Red,
        Paint.Yellow => Ink.Yellow,
        _ => null,
    };

    public static Paint ToPaint(this Ink ink) => ink switch
    {
        Ink.Black => Paint.Black,
        Ink.Red => Paint.Red,
        Ink.Yellow => Paint.Yellow,
        _ => Paint.White,
    };
}

/// <summary>An element of a design. Geometry is in whole pixels of the drawing.</summary>
public abstract class Element
{
    /// <summary>The type name written in the file (<c>rect</c>, <c>text</c>...).</summary>
    public abstract string Type { get; }

    /// <summary>An optional label for the editor and the libraries.</summary>
    public string Id { get; set; } = "";

    /// <summary>A placeholder key: the element is drawn only when that value is set and not falsy.</summary>
    public string ShowIf { get; set; } = "";

    /// <summary>Editor only: the element cannot be selected on the canvas.</summary>
    public bool Locked { get; set; }

    public abstract Element Clone();

    /// <summary>The element's bounding box (for the editor's selection).</summary>
    public abstract (int X, int Y, int W, int H) Bounds { get; }

    /// <summary>Moves the element by whole pixels.</summary>
    public abstract void Offset(int dx, int dy);

    /// <summary>A short description for the element list.</summary>
    public virtual string Describe() => string.IsNullOrEmpty(Id) ? Type.ToUpperInvariant() : $"{Type.ToUpperInvariant()} {Id}";
}

/// <summary>An element laid out in a box.</summary>
public abstract class BoxElement : Element
{
    public int X { get; set; }
    public int Y { get; set; }
    public int W { get; set; }
    public int H { get; set; }

    public override (int X, int Y, int W, int H) Bounds => (X, Y, W, H);

    public override void Offset(int dx, int dy)
    {
        X += dx;
        Y += dy;
    }
}

public sealed class RectElement : BoxElement
{
    public override string Type => "rect";
    public Paint Fill { get; set; } = Paint.None;
    public Paint Stroke { get; set; } = Paint.Black;
    public int StrokeWidth { get; set; } = 1;

    /// <summary>45° corner cut in pixels (0: square corners).</summary>
    public int Cut { get; set; }

    public override Element Clone() => (RectElement)MemberwiseClone();
}

public sealed class EllipseElement : BoxElement
{
    public override string Type => "ellipse";
    public Paint Fill { get; set; } = Paint.None;
    public Paint Stroke { get; set; } = Paint.Black;
    public int StrokeWidth { get; set; } = 1;

    public override Element Clone() => (EllipseElement)MemberwiseClone();
}

public sealed class LineElement : Element
{
    public override string Type => "line";
    public int X1 { get; set; }
    public int Y1 { get; set; }
    public int X2 { get; set; }
    public int Y2 { get; set; }
    public Paint Stroke { get; set; } = Paint.Black;
    public int StrokeWidth { get; set; } = 1;

    public override (int X, int Y, int W, int H) Bounds
    {
        get
        {
            int s = Math.Max(1, StrokeWidth);
            int x0 = Math.Min(X1, X2) - s / 2, y0 = Math.Min(Y1, Y2) - s / 2;
            return (x0, y0, Math.Abs(X2 - X1) + s, Math.Abs(Y2 - Y1) + s);
        }
    }

    public override void Offset(int dx, int dy)
    {
        X1 += dx;
        X2 += dx;
        Y1 += dy;
        Y2 += dy;
    }

    public override Element Clone() => (LineElement)MemberwiseClone();
}

public sealed class TextElement : BoxElement
{
    public override string Type => "text";
    public string Text { get; set; } = "";
    public FontFace Font { get; set; } = FontFace.Sans;
    public bool Bold { get; set; }

    /// <summary>Em size in pixels.</summary>
    public int Size { get; set; } = 16;

    public Paint Color { get; set; } = Paint.Black;
    public HAlign Align { get; set; } = HAlign.Left;
    public VAlign VAlign { get; set; } = VAlign.Top;
    public bool Wrap { get; set; }
    public bool Fit { get; set; }
    public double LineSpacing { get; set; } = 1.0;

    public override Element Clone() => (TextElement)MemberwiseClone();

    public override string Describe()
    {
        string t = Text.Replace("\r", "").Replace('\n', ' ');
        if (t.Length > 18)
        {
            t = t[..17] + "…";
        }

        return string.IsNullOrEmpty(Id) ? $"TEXT \"{t}\"" : $"TEXT {Id} \"{t}\"";
    }
}

public sealed class ImageElement : BoxElement
{
    public override string Type => "image";

    /// <summary>The original image file (PNG, JPEG, BMP or GIF), kept as it is.</summary>
    public byte[] Source { get; set; } = [];

    public ImageFit Fit { get; set; } = ImageFit.Contain;
    public bool Dither { get; set; } = true;
    public int Threshold { get; set; } = 128;
    public bool Red { get; set; } = true;
    public bool Yellow { get; set; } = true;
    public bool Invert { get; set; }
    public int Brightness { get; set; }
    public int Contrast { get; set; }

    public override Element Clone() => (ImageElement)MemberwiseClone(); // the source bytes are never changed in place
}

/// <summary>
/// Pixels drawn 1:1 (docs/design.md §6.7): freehand painting. 2 bits each in <see cref="Data"/>; a yellow pixel is
/// red there and has its bit set in <see cref="YellowData"/>, so a reader without yellow draws it red.
/// </summary>
public sealed class BitmapElement : BoxElement
{
    /// <summary>Pixel values; <see cref="Yellow"/> is stored as <see cref="Red"/> plus its yellow bit.</summary>
    public const byte Transparent = 0, White = 1, Black = 2, Red = 3, Yellow = 4;

    public override string Type => "bitmap";

    /// <summary>2 bits per pixel, rows padded to whole bytes, the first pixel in the top two bits.</summary>
    public byte[] Data { get; set; } = [];

    /// <summary>
    /// 1 bit per pixel, rows padded to whole bytes, the first pixel in the top bit: 1 = yellow (where
    /// <see cref="Data"/> holds red). Empty when no pixel was ever yellow.
    /// </summary>
    public byte[] YellowData { get; set; } = [];

    public int Stride => (W * 2 + 7) / 8;

    public int YellowStride => (W + 7) / 8;

    /// <summary>Makes <see cref="Data"/> the right size for W × H, all transparent.</summary>
    public void Reset()
    {
        Data = new byte[Math.Max(0, Stride * H)];
        YellowData = [];
    }

    public byte this[int x, int y]
    {
        get
        {
            if ((uint)x >= (uint)W || (uint)y >= (uint)H)
            {
                return Transparent;
            }

            int i = y * Stride + x / 4;
            byte v = i < Data.Length ? (byte)((Data[i] >> (6 - 2 * (x % 4))) & 3) : Transparent;
            return v == Red && YellowBit(x, y) ? Yellow : v;
        }
        set
        {
            if ((uint)x >= (uint)W || (uint)y >= (uint)H)
            {
                return;
            }

            if (Data.Length < Stride * H)
            {
                var grown = new byte[Stride * H];
                Array.Copy(Data, grown, Data.Length);
                Data = grown;
            }

            int i = y * Stride + x / 4;
            int shift = 6 - 2 * (x % 4);
            int code = value == Yellow ? Red : value & 3;
            Data[i] = (byte)((Data[i] & ~(3 << shift)) | (code << shift));
            SetYellowBit(x, y, value == Yellow);
        }
    }

    private bool YellowBit(int x, int y)
    {
        int i = y * YellowStride + x / 8;
        return i < YellowData.Length && (YellowData[i] & (0x80 >> (x % 8))) != 0;
    }

    private void SetYellowBit(int x, int y, bool on)
    {
        int i = y * YellowStride + x / 8;
        if (!on && i >= YellowData.Length)
        {
            return;
        }

        if (YellowData.Length < YellowStride * H)
        {
            var grown = new byte[YellowStride * H];
            Array.Copy(YellowData, grown, YellowData.Length);
            YellowData = grown;
        }

        YellowData[i] = (byte)(on ? YellowData[i] | (0x80 >> (x % 8)) : YellowData[i] & ~(0x80 >> (x % 8)));
    }

    public bool IsEmpty => Data.All(b => b == 0);

    /// <summary>True when a yellow bit is set: the file then carries the <c>yellow</c> field.</summary>
    public bool HasYellow => YellowData.Any(b => b != 0);

    public override Element Clone()
    {
        var copy = (BitmapElement)MemberwiseClone();
        copy.Data = (byte[])Data.Clone();
        copy.YellowData = (byte[])YellowData.Clone();
        return copy;
    }

    /// <summary>A bitmap element from a tag bitmap; pixels of <paramref name="transparent"/> are left empty.</summary>
    public static BitmapElement From(TagBitmap bitmap, int x = 0, int y = 0, Ink? transparent = null)
    {
        var e = new BitmapElement { X = x, Y = y, W = bitmap.Width, H = bitmap.Height };
        e.Reset();
        for (int j = 0; j < bitmap.Height; j++)
        {
            for (int i = 0; i < bitmap.Width; i++)
            {
                var ink = bitmap.Pixels[j * bitmap.Width + i];
                if (ink != transparent)
                {
                    e[i, j] = ink switch { Ink.White => White, Ink.Black => Black, Ink.Yellow => Yellow, _ => Red };
                }
            }
        }

        return e;
    }
}

/// <summary>A progress bar: a stroked frame and a filled part (docs/design.md §6.8).</summary>
public sealed class BarElement : BoxElement
{
    public override string Type => "bar";

    /// <summary>The value as text: placeholders allowed, read as a number after they are filled in.</summary>
    public string Value { get; set; } = "0";

    public double Max { get; set; } = 100;
    public Paint Fill { get; set; } = Paint.Black;
    public Paint Stroke { get; set; } = Paint.Black;
    public int StrokeWidth { get; set; } = 1;

    public override Element Clone() => (BarElement)MemberwiseClone();
}
