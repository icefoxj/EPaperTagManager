namespace EPaperTags.Core.Codec;

/// <summary>A type code decoded like atc1441's <c>decodeTypes</c>.</summary>
/// <param name="Code">The type code (for example 0x410B).</param>
/// <param name="ResolutionIndex">(t &gt;&gt; 5) &amp; 63.</param>
/// <param name="CanvasWidth">Canvas width, or null when atc1441 does not know the index.</param>
/// <param name="CanvasHeight">Canvas height, or null when atc1441 does not know the index.</param>
/// <param name="Display">(t &gt;&gt; 3) &amp; 3.</param>
/// <param name="ColorCode">((t &gt;&gt; 1) &amp; 3) + ((t &gt;&gt; 10) &amp; 12).</param>
/// <param name="Mirror">Mirror: true for every display kind but EPA1.</param>
/// <param name="Compression">(t &amp; 0x4000) == 0.</param>
public sealed record DecodedType(
    ushort Code,
    int ResolutionIndex,
    int? CanvasWidth,
    int? CanvasHeight,
    DisplayKind Display,
    int ColorCode,
    bool Mirror,
    bool Compression)
{
    /// <summary>The colours, or null for colour codes this library does not support.</summary>
    public ColorMode? Colors => ColorCode is >= 0 and <= 3 ? (ColorMode)ColorCode : null;

    /// <summary>atc1441 turns the "second colour" on for colour codes 1 to 4.</summary>
    public bool HasSecondColor => ColorCode is >= 1 and <= 4;

    /// <summary>
    /// Converts to a profile. A portrait canvas is drawn landscape and rotated 270° (90° clockwise); with the EPA
    /// mirror this gives the same scan order as gicisky-tag and hass-ble-esl's 0x010B profile.
    /// </summary>
    public TagProfile ToProfile()
    {
        if (CanvasWidth is not int canvasWidth || CanvasHeight is not int canvasHeight)
        {
            throw new NotSupportedException(
                $"Type 0x{Code:X4} has resolution index {ResolutionIndex}, which atc1441 does not know. Give the resolution.");
        }

        if (Colors is not ColorMode colors)
        {
            throw new NotSupportedException($"Type 0x{Code:X4} has colour code {ColorCode}, which is not supported.");
        }

        var format = Compression ? PayloadFormat.Lines : PayloadFormat.Planes;
        string name = $"type 0x{Code:X4} (decodeTypes)";

        return canvasWidth < canvasHeight
            ? new TagProfile(name, canvasHeight, canvasWidth, 270, Mirror, false, colors, format, canvasWidth)
            : new TagProfile(name, canvasWidth, canvasHeight, 0, Mirror, false, colors, format, canvasHeight);
    }
}

/// <summary>
/// A direct translation of atc1441's <c>decodeTypes</c>
/// (atc1441.github.io, ATC_GICISKY_Paper_Image_Upload.html, lines 345-451).
/// </summary>
public static class TypeDecoder
{
    public static DecodedType Decode(ushort code)
    {
        int resolution = (code >> 5) & 63;
        var display = (DisplayKind)((code >> 3) & 3);
        int colors = ((code >> 1) & 3) + ((code >> 10) & 12);
        bool compression = (code & 0x4000) == 0;

        // atc1441's table gives the canvas width × height. Indices outside the table leave the fields as they were
        // in the uploader; here they are null.
        (int Width, int Height)? size = resolution switch
        {
            0 => (104, 212),
            1 => (128, 296),
            2 => (400, 300),
            3 => (384, 640),
            4 => (640, 960),
            5 => (132, 250),
            6 => (96, 196),
            7 => (480, 640),
            8 => (128, 250),
            9 => (800, 480),
            10 => (480, 280),
            _ => null,
        };

        // TFT, EPA and EPA2 mirror; EPA1 does not. Bit 0 (singleDoubleMirror) is not used.
        bool mirror = display != DisplayKind.Epa1;

        return new DecodedType(code, resolution, size?.Width, size?.Height, display, colors, mirror, compression);
    }
}
