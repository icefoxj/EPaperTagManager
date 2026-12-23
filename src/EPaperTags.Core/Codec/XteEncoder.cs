using System.Buffers.Binary;
using EPaperTags.Core.Imaging;

namespace EPaperTags.Core.Codec;

/// <summary>An XTEK object taken apart: the buffer size and the packed pixels (2 bits each).</summary>
public sealed record XteImage(int Width, int Height, byte[] Pixels);

/// <summary>
/// The picture of a Poshiji (XTE) tag (docs/design.md §3.2): the scan canvas packed at 2 bits per pixel, run-length
/// coded and wrapped in an <c>XTEK</c> object. Written from hass-ble-esl's description (xte/image.py and wire.py) and
/// checked against its own output (testdata/vectors/hass-xte-*).
/// </summary>
public static class XteEncoder
{
    /// <summary>The 2-bit pixel codes.</summary>
    public const byte Black = 0, White = 1, Yellow = 2, Red = 3;

    /// <summary>The object's magic.</summary>
    public static ReadOnlySpan<byte> Magic => "XTEK"u8;

    /// <summary>After the total length: one image, its record at offset 17, at x 0 and y 0.</summary>
    private static ReadOnlySpan<byte> ObjectHeader => [0x01, 0, 0, 0, 0x11, 0, 0, 0, 0, 0, 0, 0, 0];

    /// <summary>The record's compression byte: run-length coding.</summary>
    public const byte CompressionRle = 1;

    /// <summary>Offset of the run-length data in the object.</summary>
    public const int DataOffset = 38;

    /// <summary>Bytes per buffer row: four pixels per byte, the row padded to whole bytes.</summary>
    public static int RowBytes(int width) => (width + 3) / 4;

    /// <summary>
    /// The pixel's code by the rules of <see cref="TagBitmap.FromRgba"/>: red, yellow, else white when it is light,
    /// else black.
    /// </summary>
    public static byte Code(Rgb color) =>
        BwrQuantizer.IsRed(color) ? Red
        : BwrQuantizer.IsYellow(color) ? Yellow
        : BwrQuantizer.Luminance(color) > 128 ? White : Black;

    /// <summary>Row by row, four pixels per byte, the first in the high bits; rows padded with black.</summary>
    public static byte[] PackPixels(RgbaImage scan)
    {
        int rowBytes = RowBytes(scan.Width);
        var packed = new byte[rowBytes * scan.Height];
        byte[] px = scan.Pixels;
        for (int y = 0; y < scan.Height; y++)
        {
            for (int x = 0; x < scan.Width; x++)
            {
                int i = (y * scan.Width + x) * 4;
                byte code = Code(new Rgb(px[i], px[i + 1], px[i + 2]));
                packed[y * rowBytes + x / 4] |= (byte)(code << (6 - 2 * (x % 4)));
            }
        }

        return packed;
    }

    /// <summary>(count, value) pairs, a run split every 255 bytes.</summary>
    public static byte[] RunLength(ReadOnlySpan<byte> data)
    {
        var output = new List<byte>(data.Length / 4 + 2);
        int pos = 0;
        while (pos < data.Length)
        {
            byte value = data[pos];
            int end = pos + 1;
            while (end < data.Length && end - pos < 255 && data[end] == value)
            {
                end++;
            }

            output.Add((byte)(end - pos));
            output.Add(value);
            pos = end;
        }

        return [.. output];
    }

    /// <summary>The inverse of <see cref="RunLength"/>; null when the pairs are broken (an odd length, a zero count).</summary>
    public static byte[]? RunLengthDecode(ReadOnlySpan<byte> data)
    {
        if (data.Length % 2 != 0)
        {
            return null;
        }

        var output = new List<byte>(data.Length * 4);
        for (int i = 0; i < data.Length; i += 2)
        {
            if (data[i] == 0)
            {
                return null;
            }

            for (int n = 0; n < data[i]; n++)
            {
                output.Add(data[i + 1]);
            }
        }

        return [.. output];
    }

    /// <summary>
    /// The <c>XTEK</c> object of one full-screen record: magic, the sum of the bytes from offset 12 (uint32 BE), the
    /// total length, the header, width, height, compression, the coded length and the run-length data. The tag's
    /// encoder restarts its runs halfway through the frame, so the halves are coded apart.
    /// </summary>
    public static byte[] ImageObject(byte[] pixels, int width, int height)
    {
        if (pixels.Length != RowBytes(width) * height)
        {
            throw new ArgumentException($"Expected {RowBytes(width) * height} bytes of packed pixels, got {pixels.Length}.",
                nameof(pixels));
        }

        int half = pixels.Length / 2;
        byte[] first = RunLength(pixels.AsSpan(0, half));
        byte[] second = RunLength(pixels.AsSpan(half));
        int dataLength = first.Length + second.Length;

        var obj = new byte[DataOffset + dataLength];
        Magic.CopyTo(obj);
        ObjectHeader.CopyTo(obj.AsSpan(12));
        BinaryPrimitives.WriteUInt32BigEndian(obj.AsSpan(25), (uint)width);
        BinaryPrimitives.WriteUInt32BigEndian(obj.AsSpan(29), (uint)height);
        obj[33] = CompressionRle;
        BinaryPrimitives.WriteUInt32BigEndian(obj.AsSpan(34), (uint)dataLength);
        first.CopyTo(obj, DataOffset);
        second.CopyTo(obj, DataOffset + first.Length);

        uint sum = 0;
        for (int i = 12; i < obj.Length; i++)
        {
            sum += obj[i];
        }

        BinaryPrimitives.WriteUInt32BigEndian(obj.AsSpan(4), sum);
        BinaryPrimitives.WriteUInt32BigEndian(obj.AsSpan(8), (uint)obj.Length);
        return obj;
    }

    /// <summary>A scan canvas as the object the tag takes.</summary>
    public static byte[] Encode(RgbaImage scan) => ImageObject(PackPixels(scan), scan.Width, scan.Height);

    /// <summary>
    /// Takes an object apart (the simulated tag and the tests): checks the magic, the sum, the lengths and the one
    /// record, and decodes the pixels. Throws <see cref="InvalidDataException"/> on any mismatch.
    /// </summary>
    public static XteImage ParseObject(ReadOnlySpan<byte> obj)
    {
        if (obj.Length < DataOffset || !obj[..4].SequenceEqual(Magic))
        {
            throw new InvalidDataException("Not an XTEK object.");
        }

        uint sum = 0;
        for (int i = 12; i < obj.Length; i++)
        {
            sum += obj[i];
        }

        if (BinaryPrimitives.ReadUInt32BigEndian(obj[4..]) != sum)
        {
            throw new InvalidDataException("The XTEK object's sum does not match.");
        }

        if (BinaryPrimitives.ReadUInt32BigEndian(obj[8..]) != obj.Length)
        {
            throw new InvalidDataException("The XTEK object's length does not match.");
        }

        if (!obj[12..25].SequenceEqual(ObjectHeader) || obj[33] != CompressionRle)
        {
            throw new InvalidDataException("The XTEK object is not one run-length coded full-screen record.");
        }

        int width = (int)BinaryPrimitives.ReadUInt32BigEndian(obj[25..]);
        int height = (int)BinaryPrimitives.ReadUInt32BigEndian(obj[29..]);
        int dataLength = (int)BinaryPrimitives.ReadUInt32BigEndian(obj[34..]);
        if (dataLength != obj.Length - DataOffset)
        {
            throw new InvalidDataException("The XTEK record's coded length does not match.");
        }

        byte[] pixels = RunLengthDecode(obj[DataOffset..])
            ?? throw new InvalidDataException("The XTEK run-length data is broken.");
        if (width <= 0 || height <= 0 || pixels.Length != RowBytes(width) * height)
        {
            throw new InvalidDataException($"The XTEK record holds {pixels.Length} bytes for {width}×{height}.");
        }

        return new XteImage(width, height, pixels);
    }

    /// <summary>The code of one pixel of a packed buffer.</summary>
    public static byte CodeAt(XteImage image, int x, int y) =>
        (byte)(image.Pixels[y * RowBytes(image.Width) + x / 4] >> (6 - 2 * (x % 4)) & 3);
}
