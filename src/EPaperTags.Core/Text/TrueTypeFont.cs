using System.Buffers.Binary;

namespace EPaperTags.Core.Text;

/// <summary>A point of a glyph outline in font units (y up), on or off the curve.</summary>
public readonly record struct OutlinePoint(double X, double Y, bool OnCurve);

/// <summary>
/// A minimal TrueType reader: just what the renderer needs (docs/design.md §6.5): cmap (formats 4 and 12), head,
/// maxp, hhea, hmtx, loca and glyf, simple and composite glyphs. No hinting, no kerning. The C++ library reads the
/// fonts the same way, so both draw the same pixels.
/// </summary>
public sealed class TrueTypeFont
{
    private readonly byte[] _data;
    private readonly int _glyf;
    private readonly int _loca;
    private readonly int _hmtx;
    private readonly bool _longLoca;
    private readonly int _numHMetrics;
    private readonly Dictionary<int, int> _cmap;
    private readonly Dictionary<int, List<OutlinePoint[]>> _cache = [];

    public int UnitsPerEm { get; }
    public int GlyphCount { get; }
    public string Name { get; }

    private TrueTypeFont(byte[] data, string name)
    {
        _data = data;
        Name = name;
        int tables = U16(4);
        var offsets = new Dictionary<string, int>();
        for (int i = 0; i < tables; i++)
        {
            int rec = 12 + i * 16;
            string tag = System.Text.Encoding.ASCII.GetString(data, rec, 4);
            offsets[tag] = (int)U32(rec + 8);
        }

        int Need(string tag) => offsets.TryGetValue(tag, out int o) ? o : throw new InvalidDataException($"The font {name} has no {tag} table.");

        int head = Need("head");
        UnitsPerEm = U16(head + 18);
        _longLoca = I16(head + 50) != 0;
        GlyphCount = U16(Need("maxp") + 4);
        _numHMetrics = U16(Need("hhea") + 34);
        _hmtx = Need("hmtx");
        _loca = Need("loca");
        _glyf = Need("glyf");
        _cmap = ReadCmap(Need("cmap"));
    }

    public static TrueTypeFont Load(byte[] data, string name = "font") => new(data, name);

    /// <summary>The glyph of a code point, or 0 (.notdef) when the font has none.</summary>
    public int GlyphIndex(int codePoint) => _cmap.TryGetValue(codePoint, out int g) ? g : 0;

    public bool HasGlyph(int codePoint) => _cmap.ContainsKey(codePoint);

    /// <summary>Advance width in font units (hmtx; glyphs past the last metric use the last one).</summary>
    public int AdvanceWidth(int glyph)
    {
        int i = Math.Min(glyph, _numHMetrics - 1);
        return U16(_hmtx + 4 * i);
    }

    /// <summary>The glyph's contours in font units, composites resolved.</summary>
    public IReadOnlyList<OutlinePoint[]> Contours(int glyph)
    {
        if (!_cache.TryGetValue(glyph, out var contours))
        {
            contours = [];
            AddGlyph(glyph, 1, 0, 0, 1, 0, 0, contours, 0);
            _cache[glyph] = contours;
        }

        return contours;
    }

    // ---------------------------------------------------------------- glyf

    private void AddGlyph(int glyph, double a, double b, double c, double d, double dx, double dy,
        List<OutlinePoint[]> output, int depth)
    {
        if (glyph < 0 || glyph >= GlyphCount || depth > 8)
        {
            return;
        }

        int start, end;
        if (_longLoca)
        {
            start = (int)U32(_loca + 4 * glyph);
            end = (int)U32(_loca + 4 * glyph + 4);
        }
        else
        {
            start = U16(_loca + 2 * glyph) * 2;
            end = U16(_loca + 2 * glyph + 2) * 2;
        }

        if (end <= start)
        {
            return; // an empty glyph (space)
        }

        int p = _glyf + start;
        int contourCount = I16(p);
        p += 10;
        if (contourCount >= 0)
        {
            AddSimple(p, contourCount, a, b, c, d, dx, dy, output);
        }
        else
        {
            AddComposite(p, a, b, c, d, dx, dy, output, depth);
        }
    }

    private void AddSimple(int p, int contourCount, double a, double b, double c, double d, double dx, double dy,
        List<OutlinePoint[]> output)
    {
        var ends = new int[contourCount];
        for (int i = 0; i < contourCount; i++)
        {
            ends[i] = U16(p + 2 * i);
        }

        p += 2 * contourCount;
        int pointCount = contourCount == 0 ? 0 : ends[^1] + 1;
        int instructionLength = U16(p);
        p += 2 + instructionLength;

        var flags = new byte[pointCount];
        for (int i = 0; i < pointCount;)
        {
            byte f = _data[p++];
            flags[i++] = f;
            if ((f & 8) != 0)
            {
                int repeat = _data[p++];
                while (repeat-- > 0 && i < pointCount)
                {
                    flags[i++] = f;
                }
            }
        }

        var xs = new int[pointCount];
        int v = 0;
        for (int i = 0; i < pointCount; i++)
        {
            byte f = flags[i];
            if ((f & 2) != 0)
            {
                int delta = _data[p++];
                v += (f & 16) != 0 ? delta : -delta;
            }
            else if ((f & 16) == 0)
            {
                v += I16(p);
                p += 2;
            }

            xs[i] = v;
        }

        var ys = new int[pointCount];
        v = 0;
        for (int i = 0; i < pointCount; i++)
        {
            byte f = flags[i];
            if ((f & 4) != 0)
            {
                int delta = _data[p++];
                v += (f & 32) != 0 ? delta : -delta;
            }
            else if ((f & 32) == 0)
            {
                v += I16(p);
                p += 2;
            }

            ys[i] = v;
        }

        int first = 0;
        for (int k = 0; k < contourCount; k++)
        {
            int last = ends[k];
            if (last < first)
            {
                continue;
            }

            var contour = new OutlinePoint[last - first + 1];
            for (int i = first; i <= last; i++)
            {
                double x = xs[i], y = ys[i];
                contour[i - first] = new OutlinePoint(a * x + c * y + dx, b * x + d * y + dy, (flags[i] & 1) != 0);
            }

            output.Add(contour);
            first = last + 1;
        }
    }

    private void AddComposite(int p, double a, double b, double c, double d, double dx, double dy,
        List<OutlinePoint[]> output, int depth)
    {
        const int ArgsAreWords = 0x0001, ArgsAreXy = 0x0002, HaveScale = 0x0008, MoreComponents = 0x0020,
            XyScale = 0x0040, TwoByTwo = 0x0080;
        while (true)
        {
            int flags = U16(p);
            int glyph = U16(p + 2);
            p += 4;
            double arg1, arg2;
            if ((flags & ArgsAreWords) != 0)
            {
                arg1 = I16(p);
                arg2 = I16(p + 2);
                p += 4;
            }
            else
            {
                arg1 = (sbyte)_data[p];
                arg2 = (sbyte)_data[p + 1];
                p += 2;
            }

            double ca = 1, cb = 0, cc = 0, cd = 1;
            if ((flags & HaveScale) != 0)
            {
                ca = cd = F2Dot14(p);
                p += 2;
            }
            else if ((flags & XyScale) != 0)
            {
                ca = F2Dot14(p);
                cd = F2Dot14(p + 2);
                p += 4;
            }
            else if ((flags & TwoByTwo) != 0)
            {
                ca = F2Dot14(p);
                cb = F2Dot14(p + 2);
                cc = F2Dot14(p + 4);
                cd = F2Dot14(p + 6);
                p += 8;
            }

            // Point matching (args are point numbers) is not supported: the component is placed at the origin.
            double ox = (flags & ArgsAreXy) != 0 ? arg1 : 0;
            double oy = (flags & ArgsAreXy) != 0 ? arg2 : 0;

            // The component's transform, then the parent's: x' = a·x + c·y + dx.
            double na = a * ca + c * cb, nb = b * ca + d * cb;
            double nc = a * cc + c * cd, nd = b * cc + d * cd;
            double ndx = a * ox + c * oy + dx, ndy = b * ox + d * oy + dy;
            AddGlyph(glyph, na, nb, nc, nd, ndx, ndy, output, depth + 1);

            if ((flags & MoreComponents) == 0)
            {
                break;
            }
        }
    }

    // ---------------------------------------------------------------- cmap

    private Dictionary<int, int> ReadCmap(int cmap)
    {
        int count = U16(cmap + 2);
        int best = -1, bestRank = int.MaxValue;
        for (int i = 0; i < count; i++)
        {
            int rec = cmap + 4 + i * 8;
            int platform = U16(rec), encoding = U16(rec + 2);
            int rank = (platform, encoding) switch
            {
                (3, 10) => 0,
                (3, 1) => 1,
                (0, _) => 2,
                _ => int.MaxValue,
            };
            if (rank < bestRank)
            {
                bestRank = rank;
                best = cmap + (int)U32(rec + 4);
            }
        }

        if (best < 0)
        {
            throw new InvalidDataException($"The font {Name} has no Unicode cmap.");
        }

        var map = new Dictionary<int, int>();
        int format = U16(best);
        if (format == 4)
        {
            int segCount = U16(best + 6) / 2;
            int endCodes = best + 14;
            int startCodes = endCodes + 2 * segCount + 2;
            int deltas = startCodes + 2 * segCount;
            int rangeOffsets = deltas + 2 * segCount;
            for (int s = 0; s < segCount; s++)
            {
                int endCode = U16(endCodes + 2 * s), startCode = U16(startCodes + 2 * s);
                int delta = I16(deltas + 2 * s);
                int rangeOffset = U16(rangeOffsets + 2 * s);
                for (int ch = startCode; ch <= endCode && ch != 0xFFFF; ch++)
                {
                    int g;
                    if (rangeOffset == 0)
                    {
                        g = (ch + delta) & 0xFFFF;
                    }
                    else
                    {
                        int addr = rangeOffsets + 2 * s + rangeOffset + 2 * (ch - startCode);
                        g = U16(addr);
                        if (g != 0)
                        {
                            g = (g + delta) & 0xFFFF;
                        }
                    }

                    if (g != 0)
                    {
                        map[ch] = g;
                    }
                }
            }
        }
        else if (format == 12)
        {
            long groups = U32(best + 12);
            for (long gi = 0; gi < groups; gi++)
            {
                int rec = best + 16 + (int)gi * 12;
                long startChar = U32(rec), endChar = U32(rec + 4), startGlyph = U32(rec + 8);
                for (long ch = startChar; ch <= endChar; ch++)
                {
                    map[(int)ch] = (int)(startGlyph + (ch - startChar));
                }
            }
        }
        else
        {
            throw new InvalidDataException($"The font {Name} has a cmap of format {format}, which is not supported.");
        }

        return map;
    }

    // ---------------------------------------------------------------- bytes (big-endian)

    private int U16(int p) => BinaryPrimitives.ReadUInt16BigEndian(_data.AsSpan(p, 2));
    private int I16(int p) => BinaryPrimitives.ReadInt16BigEndian(_data.AsSpan(p, 2));
    private long U32(int p) => BinaryPrimitives.ReadUInt32BigEndian(_data.AsSpan(p, 4));
    private double F2Dot14(int p) => I16(p) / 16384.0;
}
