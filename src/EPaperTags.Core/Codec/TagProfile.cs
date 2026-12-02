namespace EPaperTags.Core.Codec;

/// <summary>Screen colours, in the order of atc1441's <c>decodeTypes</c>.</summary>
public enum ColorMode
{
    BlackWhite = 0,
    BlackWhiteRed = 1,
    BlackWhiteYellow = 2,
    BlackWhiteRedYellow = 3,
}

/// <summary>Display kind, in the order of atc1441's <c>decodeTypes</c>.</summary>
public enum DisplayKind
{
    Tft = 0,
    Epa = 1,
    Epa1 = 2,
    Epa2 = 3,
}

/// <summary>How the planes are wrapped for the upload.</summary>
public enum PayloadFormat
{
    /// <summary>The white plane followed by the red plane, no header.</summary>
    Planes,

    /// <summary>
    /// A 4-byte header and each line preceded by <c>75 n+7 n 00 00 00 00</c> (QuickLZ format with a zero control
    /// word: the data is not compressed).
    /// </summary>
    Lines,
}

/// <summary>Everything needed to draw and encode an image for a tag.</summary>
/// <param name="Name">A description for the user.</param>
/// <param name="Width">Width of the drawing (on our tags, the long side).</param>
/// <param name="Height">Height of the drawing (the short side).</param>
/// <param name="RotationCcw">
/// Rotation applied to the drawing to get the scan canvas (0, 90, 180 or 270°, counter-clockwise, as in
/// hass-ble-esl).
/// </param>
/// <param name="MirrorX">Horizontal mirror after the rotation.</param>
/// <param name="MirrorY">Vertical mirror after the rotation.</param>
/// <param name="Colors">Screen colours.</param>
/// <param name="Format">Upload format.</param>
/// <param name="VisibleHeight">Rows of the drawing really seen on the screen (counted from the top).</param>
public sealed record TagProfile(
    string Name,
    int Width,
    int Height,
    int RotationCcw,
    bool MirrorX,
    bool MirrorY,
    ColorMode Colors,
    PayloadFormat Format,
    int VisibleHeight)
{
    public bool HasSecondColor => Colors != ColorMode.BlackWhite;

    /// <summary>True when the rotation swaps width and height.</summary>
    public bool IsSideways => RotationCcw % 180 != 0;

    /// <summary>Width of the canvas scanned row by row (atc1441's uploader "Width").</summary>
    public int ScanWidth => IsSideways ? Height : Width;

    /// <summary>Height of the canvas scanned row by row (atc1441's uploader "Height").</summary>
    public int ScanHeight => IsSideways ? Width : Height;

    /// <summary>Bytes per plane (1 bit per pixel).</summary>
    public int PlaneBytes => (ScanWidth * ScanHeight + 7) / 8;

    /// <summary>Number of planes: 1 in black and white, 2 with the second colour.</summary>
    public int PlaneCount => HasSecondColor ? 2 : 1;

    /// <summary>Total size of the data sent to the tag.</summary>
    public int PayloadBytes => Format == PayloadFormat.Planes
        ? PlaneBytes * PlaneCount
        : 4 + PlaneCount * ScanWidth * (7 + ScanHeight / 8);

    /// <summary>
    /// A copy with another scan canvas size (width × height, like the Width and Height fields of atc1441's
    /// uploader), keeping the rotation, mirror and colours.
    /// </summary>
    public TagProfile WithScanSize(int scanWidth, int scanHeight)
    {
        int width = IsSideways ? scanHeight : scanWidth;
        int height = IsSideways ? scanWidth : scanHeight;
        return this with
        {
            Name = $"{Name}, canvas {scanWidth}×{scanHeight}",
            Width = width,
            Height = height,
            VisibleHeight = height,
        };
    }

    public override string ToString() =>
        $"{Name}: drawing {Width}×{Height}, canvas {ScanWidth}×{ScanHeight}, rotation {RotationCcw}°, " +
        $"mirror {(MirrorX ? "on" : "off")}, {Colors}, {Format}, {PayloadBytes} bytes";
}
