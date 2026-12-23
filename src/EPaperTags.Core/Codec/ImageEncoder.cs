using System.Buffers.Binary;
using EPaperTags.Core.Imaging;

namespace EPaperTags.Core.Codec;

/// <summary>Turns the drawing into the bytes the tag expects.</summary>
public static class ImageEncoder
{
    /// <summary>The byte that opens each line in the <see cref="PayloadFormat.Lines"/> format.</summary>
    public const byte LineHeader = 0x75;

    /// <summary>
    /// Rotates and mirrors the drawing to get the scan canvas, in the order of hass-ble-esl's <c>scan_order</c>:
    /// the rotation first, then the mirrors.
    /// </summary>
    public static RgbaImage ToScanCanvas(RgbaImage drawing, TagProfile profile)
    {
        if (drawing.Width != profile.Width || drawing.Height != profile.Height)
        {
            throw new ArgumentException(
                $"The drawing is {drawing.Width}×{drawing.Height}, but the profile expects {profile.Width}×{profile.Height}.",
                nameof(drawing));
        }

        var scan = ImageTransforms.RotateCounterClockwise(drawing, profile.RotationCcw);
        if (profile.MirrorX)
        {
            scan = ImageTransforms.MirrorHorizontal(scan);
        }

        if (profile.MirrorY)
        {
            scan = ImageTransforms.MirrorVertical(scan);
        }

        return scan;
    }

    /// <summary>Encodes a scan canvas with the profile's options.</summary>
    public static byte[] Encode(RgbaImage scan, TagProfile profile)
    {
        if (scan.Width != profile.ScanWidth || scan.Height != profile.ScanHeight)
        {
            throw new ArgumentException(
                $"The canvas is {scan.Width}×{scan.Height}, but the profile expects {profile.ScanWidth}×{profile.ScanHeight}.",
                nameof(scan));
        }

        // The Poshiji tags take their four colours in an XTEK object.
        if (profile.Format == PayloadFormat.Xtek)
        {
            return XteEncoder.Encode(scan);
        }

        if (profile.Colors == ColorMode.BlackWhiteRedYellow)
        {
            throw new NotSupportedException("Four-colour (BWRY) PickSmart tags use another format, which is not supported.");
        }

        return Encode(scan, profile.HasSecondColor, profile.Format);
    }

    /// <summary>
    /// The whole path from a drawing of inks: rotate, mirror, pack. A PickSmart tag has one colour plane, which a
    /// black-white-yellow tag shows in yellow: its yellow pixels go into that plane.
    /// </summary>
    public static byte[] EncodeDrawing(TagBitmap drawing, TagProfile profile)
    {
        if (profile.Protocol == TagProtocol.PickSmart && profile.Colors == ColorMode.BlackWhiteYellow)
        {
            drawing = drawing.Replaced(Ink.Yellow, Ink.Red);
        }

        return Encode(ToScanCanvas(drawing.ToRgba(), profile), profile);
    }

    /// <summary>
    /// Encodes a canvas exactly like atc1441's <c>getPixelData</c>, with two deliberate differences in the lines
    /// format: the red plane is the real one (atc1441 sends zeros) and the height must be a multiple of 8.
    /// </summary>
    public static byte[] Encode(RgbaImage scan, bool secondColor, PayloadFormat format)
    {
        var (white, red) = PackPlanes(scan);
        return format switch
        {
            PayloadFormat.Planes => secondColor ? [.. white, .. red] : white,
            PayloadFormat.Lines => LineBlocks(white, secondColor ? red : null, lines: scan.Width, linePixels: scan.Height),
            _ => throw new ArgumentOutOfRangeException(nameof(format)),
        };
    }

    /// <summary>
    /// Walks the pixels in memory order (row by row) and builds both planes, most significant bit first. White
    /// plane: 1 = white. Red plane: 1 = red. A last, incomplete byte is padded with zeros on the right.
    /// </summary>
    public static (byte[] White, byte[] Red) PackPlanes(RgbaImage scan)
    {
        int count = scan.Width * scan.Height;
        var white = new byte[(count + 7) / 8];
        var red = new byte[(count + 7) / 8];
        byte[] px = scan.Pixels;

        for (int i = 0; i < count; i++)
        {
            var color = new Rgb(px[i * 4], px[i * 4 + 1], px[i * 4 + 2]);
            byte mask = (byte)(1 << (7 - (i % 8)));

            if (BwrQuantizer.Luminance(color) > 128)
            {
                white[i / 8] |= mask;
            }

            if (BwrQuantizer.IsRed(color))
            {
                red[i / 8] |= mask;
            }
        }

        return (white, red);
    }

    /// <summary>
    /// Lines format: 4 bytes with the total size (uint32 LE, including these 4 bytes, as atc1441, hass-ble-esl and
    /// OpenEPaperLink do) and, for each plane, a line <c>75 n+7 n 00 00 00 00</c> + n bytes for each of the
    /// <paramref name="lines"/> lines.
    /// </summary>
    public static byte[] LineBlocks(byte[] white, byte[]? red, int lines, int linePixels)
    {
        if (linePixels % 8 != 0)
        {
            throw new NotSupportedException($"The lines format needs lines of a multiple of 8 pixels (these have {linePixels}).");
        }

        int lineBytes = linePixels / 8;
        if (lineBytes + 7 > byte.MaxValue)
        {
            throw new NotSupportedException($"Lines of {lineBytes} bytes do not fit the 1-byte header.");
        }

        byte[][] planes = red is null ? [white] : [white, red];
        var output = new byte[4 + planes.Length * lines * (7 + lineBytes)];
        int pos = 4;

        foreach (var plane in planes)
        {
            for (int line = 0; line < lines; line++)
            {
                output[pos++] = LineHeader;
                output[pos++] = (byte)(lineBytes + 7);
                output[pos++] = (byte)lineBytes;
                pos += 4; // QuickLZ control word at zero: literals only
                Array.Copy(plane, line * lineBytes, output, pos, lineBytes);
                pos += lineBytes;
            }
        }

        BinaryPrimitives.WriteUInt32LittleEndian(output, (uint)output.Length);
        return output;
    }
}
