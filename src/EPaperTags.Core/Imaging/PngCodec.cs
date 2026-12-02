using System.Buffers.Binary;
using System.IO.Compression;

namespace EPaperTags.Core.Imaging;

/// <summary>Decodes an image file (PNG, JPEG, BMP, GIF...) to RGBA.</summary>
public interface IImageDecoder
{
    /// <summary>The image, or null when the file is not an image this decoder reads.</summary>
    RgbaImage? Decode(byte[] file);
}

/// <summary>
/// A small PNG reader and writer, so the portable core can load PNG images, write previews and run its tests without
/// any platform API. Reads every colour type and bit depth of PNG without interlacing (Adam7 is read too); writes
/// 8-bit RGBA. Other formats (JPEG, BMP, GIF) come from the platform's decoder (WIC on Windows, stb in C++).
/// </summary>
public sealed class PngCodec : IImageDecoder
{
    public static readonly PngCodec Instance = new();

    private static readonly byte[] Signature = [0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A];

    public static bool IsPng(ReadOnlySpan<byte> file) => file.Length >= 8 && file[..8].SequenceEqual(Signature);

    RgbaImage? IImageDecoder.Decode(byte[] file) => IsPng(file) ? Decode(file) : null;

    // ---------------------------------------------------------------- reading

    public static RgbaImage Decode(byte[] file)
    {
        if (!IsPng(file))
        {
            throw new InvalidDataException("Not a PNG file.");
        }

        int width = 0, height = 0, depth = 0, colorType = 0, interlace = 0;
        byte[]? palette = null;
        byte[]? alphaTable = null;
        int[]? transparentKey = null;
        using var idat = new MemoryStream();
        int p = 8;
        while (p + 8 <= file.Length)
        {
            int length = (int)BinaryPrimitives.ReadUInt32BigEndian(file.AsSpan(p));
            string type = System.Text.Encoding.ASCII.GetString(file, p + 4, 4);
            int data = p + 8;
            if (length < 0 || data + length > file.Length)
            {
                throw new InvalidDataException("A PNG chunk runs past the end of the file.");
            }

            var chunk = file.AsSpan(data, length);
            switch (type)
            {
                case "IHDR":
                    width = (int)BinaryPrimitives.ReadUInt32BigEndian(chunk);
                    height = (int)BinaryPrimitives.ReadUInt32BigEndian(chunk[4..]);
                    depth = chunk[8];
                    colorType = chunk[9];
                    interlace = chunk[12];
                    break;
                case "PLTE":
                    palette = chunk.ToArray();
                    break;
                case "tRNS":
                    if (colorType == 3)
                    {
                        alphaTable = chunk.ToArray();
                    }
                    else if (colorType == 0 && length >= 2)
                    {
                        transparentKey = [BinaryPrimitives.ReadUInt16BigEndian(chunk)];
                    }
                    else if (colorType == 2 && length >= 6)
                    {
                        transparentKey =
                        [
                            BinaryPrimitives.ReadUInt16BigEndian(chunk), BinaryPrimitives.ReadUInt16BigEndian(chunk[2..]),
                            BinaryPrimitives.ReadUInt16BigEndian(chunk[4..]),
                        ];
                    }

                    break;
                case "IDAT":
                    idat.Write(chunk);
                    break;
            }

            p = data + length + 4;
            if (type == "IEND")
            {
                break;
            }
        }

        if (width <= 0 || height <= 0 || width > 16384 || height > 16384)
        {
            throw new InvalidDataException("The PNG has no valid size.");
        }

        int channels = colorType switch
        {
            0 => 1,
            2 => 3,
            3 => 1,
            4 => 2,
            6 => 4,
            _ => throw new InvalidDataException($"PNG colour type {colorType} is not valid."),
        };
        if (colorType == 3 && palette is null)
        {
            throw new InvalidDataException("A palette PNG without a palette.");
        }

        byte[] raw;
        idat.Position = 0;
        using (var z = new ZLibStream(idat, CompressionMode.Decompress))
        using (var outStream = new MemoryStream())
        {
            z.CopyTo(outStream);
            raw = outStream.ToArray();
        }

        var image = new RgbaImage(width, height);
        int bitsPerPixel = channels * depth;
        int bpp = Math.Max(1, bitsPerPixel / 8);
        int offset = 0;
        if (interlace == 0)
        {
            Unfilter(raw, ref offset, width, height, bitsPerPixel, bpp, (x, y, line, lp) =>
                Store(image, x, y, line, lp, colorType, depth, palette, alphaTable, transparentKey));
        }
        else
        {
            int[] x0 = [0, 4, 0, 2, 0, 1, 0], y0 = [0, 0, 4, 0, 2, 0, 1];
            int[] dx = [8, 8, 4, 4, 2, 2, 1], dy = [8, 8, 8, 4, 4, 2, 2];
            for (int pass = 0; pass < 7; pass++)
            {
                int pw = (width - x0[pass] + dx[pass] - 1) / dx[pass];
                int ph = (height - y0[pass] + dy[pass] - 1) / dy[pass];
                if (pw <= 0 || ph <= 0)
                {
                    continue;
                }

                int ps = pass;
                Unfilter(raw, ref offset, pw, ph, bitsPerPixel, bpp, (x, y, line, lp) =>
                    Store(image, x0[ps] + x * dx[ps], y0[ps] + y * dy[ps], line, lp, colorType, depth, palette, alphaTable,
                        transparentKey));
            }
        }

        return image;
    }

    private delegate void PixelSink(int x, int y, byte[] line, int pixel);

    private static void Unfilter(byte[] raw, ref int offset, int w, int h, int bitsPerPixel, int bpp, PixelSink sink)
    {
        int stride = (w * bitsPerPixel + 7) / 8;
        var prev = new byte[stride];
        var line = new byte[stride];
        for (int y = 0; y < h; y++)
        {
            if (offset + 1 + stride > raw.Length)
            {
                throw new InvalidDataException("The PNG's image data is too short.");
            }

            int filter = raw[offset];
            Array.Copy(raw, offset + 1, line, 0, stride);
            offset += 1 + stride;
            for (int i = 0; i < stride; i++)
            {
                int a = i >= bpp ? line[i - bpp] : 0;
                int b = prev[i];
                int c = i >= bpp ? prev[i - bpp] : 0;
                int v = filter switch
                {
                    0 => 0,
                    1 => a,
                    2 => b,
                    3 => (a + b) >> 1,
                    4 => Paeth(a, b, c),
                    _ => throw new InvalidDataException($"PNG filter {filter} is not valid."),
                };
                line[i] = (byte)(line[i] + v);
            }

            for (int x = 0; x < w; x++)
            {
                sink(x, y, line, x);
            }

            (prev, line) = (line, prev);
        }
    }

    private static int Paeth(int a, int b, int c)
    {
        int p = a + b - c;
        int pa = Math.Abs(p - a), pb = Math.Abs(p - b), pc = Math.Abs(p - c);
        return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
    }

    /// <summary>Sample number <paramref name="index"/> of a line at this bit depth.</summary>
    private static int Sample(byte[] line, int index, int depth) => depth switch
    {
        8 => line[index],
        16 => (line[2 * index] << 8) | line[2 * index + 1],
        _ => (line[index * depth / 8] >> (8 - depth - index * depth % 8)) & ((1 << depth) - 1),
    };

    private static byte To8(int v, int depth) => depth switch
    {
        8 => (byte)v,
        16 => (byte)(v >> 8),
        _ => (byte)(v * 255 / ((1 << depth) - 1)),
    };

    private static void Store(RgbaImage img, int x, int y, byte[] line, int px, int colorType, int depth, byte[]? palette,
        byte[]? alphaTable, int[]? key)
    {
        byte r, g, b, a = 255;
        switch (colorType)
        {
            case 0:
            {
                int v = Sample(line, px, depth);
                r = g = b = To8(v, depth);
                if (key is not null && v == key[0])
                {
                    a = 0;
                }

                break;
            }

            case 2:
            {
                int vr = Sample(line, px * 3, depth), vg = Sample(line, px * 3 + 1, depth), vb = Sample(line, px * 3 + 2, depth);
                r = To8(vr, depth);
                g = To8(vg, depth);
                b = To8(vb, depth);
                if (key is not null && vr == key[0] && vg == key[1] && vb == key[2])
                {
                    a = 0;
                }

                break;
            }

            case 3:
            {
                int i = Sample(line, px, depth);
                if (3 * i + 2 < palette!.Length)
                {
                    r = palette[3 * i];
                    g = palette[3 * i + 1];
                    b = palette[3 * i + 2];
                }
                else
                {
                    r = g = b = 0;
                }

                if (alphaTable is not null && i < alphaTable.Length)
                {
                    a = alphaTable[i];
                }

                break;
            }

            case 4:
                r = g = b = To8(Sample(line, px * 2, depth), depth);
                a = To8(Sample(line, px * 2 + 1, depth), depth);
                break;
            default:
                r = To8(Sample(line, px * 4, depth), depth);
                g = To8(Sample(line, px * 4 + 1, depth), depth);
                b = To8(Sample(line, px * 4 + 2, depth), depth);
                a = To8(Sample(line, px * 4 + 3, depth), depth);
                break;
        }

        int o = (y * img.Width + x) * 4;
        img.Pixels[o] = r;
        img.Pixels[o + 1] = g;
        img.Pixels[o + 2] = b;
        img.Pixels[o + 3] = a;
    }

    // ---------------------------------------------------------------- writing

    public static byte[] Encode(RgbaImage image)
    {
        using var ms = new MemoryStream();
        ms.Write(Signature);
        var ihdr = new byte[13];
        BinaryPrimitives.WriteUInt32BigEndian(ihdr, (uint)image.Width);
        BinaryPrimitives.WriteUInt32BigEndian(ihdr.AsSpan(4), (uint)image.Height);
        ihdr[8] = 8;
        ihdr[9] = 6;
        WriteChunk(ms, "IHDR", ihdr);

        using var raw = new MemoryStream();
        using (var z = new ZLibStream(raw, CompressionLevel.Optimal, leaveOpen: true))
        {
            int stride = image.Width * 4;
            for (int y = 0; y < image.Height; y++)
            {
                z.WriteByte(0);
                z.Write(image.Pixels, y * stride, stride);
            }
        }

        WriteChunk(ms, "IDAT", raw.ToArray());
        WriteChunk(ms, "IEND", []);
        return ms.ToArray();
    }

    public static void Save(RgbaImage image, string path) => File.WriteAllBytes(path, Encode(image));

    private static void WriteChunk(Stream s, string type, byte[] data)
    {
        Span<byte> len = stackalloc byte[4];
        BinaryPrimitives.WriteUInt32BigEndian(len, (uint)data.Length);
        s.Write(len);
        var typeBytes = System.Text.Encoding.ASCII.GetBytes(type);
        s.Write(typeBytes);
        s.Write(data);
        uint crc = Crc32(typeBytes, 0xFFFFFFFF);
        crc = Crc32(data, crc) ^ 0xFFFFFFFF;
        BinaryPrimitives.WriteUInt32BigEndian(len, crc);
        s.Write(len);
    }

    private static readonly uint[] CrcTable = MakeCrcTable();

    private static uint[] MakeCrcTable()
    {
        var t = new uint[256];
        for (uint n = 0; n < 256; n++)
        {
            uint c = n;
            for (int k = 0; k < 8; k++)
            {
                c = (c & 1) != 0 ? 0xEDB88320 ^ (c >> 1) : c >> 1;
            }

            t[n] = c;
        }

        return t;
    }

    private static uint Crc32(byte[] data, uint crc)
    {
        foreach (byte b in data)
        {
            crc = CrcTable[(crc ^ b) & 0xFF] ^ (crc >> 8);
        }

        return crc;
    }
}
