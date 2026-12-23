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

    /// <summary>
    /// The Poshiji (XTE) tags: 2 bits per pixel, run-length coded in an <c>XTEK</c> object (docs/design.md §3.2).
    /// It goes with the XTE upload protocol.
    /// </summary>
    Xtek,
}

/// <summary>The Bluetooth protocol a tag speaks (docs/design.md §3).</summary>
public enum TagProtocol
{
    /// <summary>Gicisky / PICKSMART: service FEF0, commands 01–03, the tag asks for each part.</summary>
    PickSmart,

    /// <summary>Poshiji (XTE): a 128-bit service, <c>XTE</c> frames, numbered blocks of an <c>XTEK</c> object.</summary>
    Xte,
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
    /// <summary>True when the tag shows a colour besides black and white (a second plane in the PickSmart formats).</summary>
    public bool HasSecondColor => Colors != ColorMode.BlackWhite;

    /// <summary>True when the tag shows red.</summary>
    public bool HasRed => Colors is ColorMode.BlackWhiteRed or ColorMode.BlackWhiteRedYellow;

    /// <summary>True when the tag shows yellow.</summary>
    public bool HasYellow => Colors is ColorMode.BlackWhiteYellow or ColorMode.BlackWhiteRedYellow;

    /// <summary>The colours in short: BW, BWR, BWY or BWRY.</summary>
    public string ColorLetters => Colors switch
    {
        ColorMode.BlackWhite => "BW",
        ColorMode.BlackWhiteRed => "BWR",
        ColorMode.BlackWhiteYellow => "BWY",
        _ => "BWRY",
    };

    /// <summary>The upload protocol, which the payload format decides.</summary>
    public TagProtocol Protocol => Format == PayloadFormat.Xtek ? TagProtocol.Xte : TagProtocol.PickSmart;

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

    /// <summary>
    /// Total size of the data sent to the tag. In the XTEK format, the packed pixels before the run-length coding
    /// (each row padded to 4 pixels); the object sent is smaller or larger, depending on the picture.
    /// </summary>
    public int PayloadBytes => Format switch
    {
        PayloadFormat.Planes => PlaneBytes * PlaneCount,
        PayloadFormat.Xtek => (ScanWidth + 3) / 4 * ScanHeight,
        _ => 4 + PlaneCount * ScanWidth * (7 + ScanHeight / 8),
    };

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
