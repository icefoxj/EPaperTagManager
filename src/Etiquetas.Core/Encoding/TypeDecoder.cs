namespace Etiquetas.Core.Encoding;

/// <summary>Resultado de descodificar um código de tipo como o <c>decodeTypes</c> do atc1441.</summary>
/// <param name="Code">O código de tipo (por exemplo 0x410B).</param>
/// <param name="ResolutionIndex">(t &gt;&gt; 5) &amp; 63.</param>
/// <param name="CanvasWidth">Largura do canvas, ou null se o atc1441 não conhecer o índice.</param>
/// <param name="CanvasHeight">Altura do canvas, ou null se o atc1441 não conhecer o índice.</param>
/// <param name="Display">(t &gt;&gt; 3) &amp; 3.</param>
/// <param name="ColorCode">((t &gt;&gt; 1) &amp; 3) + ((t &gt;&gt; 10) &amp; 12).</param>
/// <param name="Mirror">Espelho: verdadeiro em todos os tipos de ecrã menos o EPA1.</param>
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
    /// <summary>As cores, ou null para códigos de cor que este programa não suporta.</summary>
    public ColorMode? Colors => ColorCode is >= 0 and <= 3 ? (ColorMode)ColorCode : null;

    /// <summary>O atc1441 liga a "segunda cor" nos códigos de cor 1 a 4.</summary>
    public bool HasSecondColor => ColorCode is >= 1 and <= 4;

    /// <summary>
    /// Converte para um perfil. Um canvas em retrato é desenhado deitado e rodado 270°
    /// (90° no sentido dos ponteiros); com o espelho do EPA, isto dá a mesma ordem de
    /// varrimento que o gicisky-tag e o perfil 0x010B do hass-ble-esl.
    /// </summary>
    public TagProfile ToProfile()
    {
        if (CanvasWidth is not int canvasWidth || CanvasHeight is not int canvasHeight)
        {
            throw new NotSupportedException(
                $"O tipo 0x{Code:X4} tem o índice de resolução {ResolutionIndex}, que o atc1441 não conhece. Use --resolucao.");
        }

        if (Colors is not ColorMode colors)
        {
            throw new NotSupportedException($"O tipo 0x{Code:X4} tem o código de cor {ColorCode}, que não é suportado.");
        }

        var format = Compression ? PayloadFormat.Lines : PayloadFormat.Planes;
        string name = $"tipo 0x{Code:X4} (decodeTypes)";

        return canvasWidth < canvasHeight
            ? new TagProfile(name, canvasHeight, canvasWidth, 270, Mirror, false, colors, format, canvasWidth)
            : new TagProfile(name, canvasWidth, canvasHeight, 0, Mirror, false, colors, format, canvasHeight);
    }
}

/// <summary>
/// Tradução direta do <c>decodeTypes</c> do atc1441
/// (referencias/atc1441/ATC_GICISKY_Paper_Image_Upload.html, linhas 345-451).
/// </summary>
public static class TypeDecoder
{
    public static DecodedType Decode(ushort code)
    {
        int resolution = (code >> 5) & 63;
        var display = (DisplayKind)((code >> 3) & 3);
        int colors = ((code >> 1) & 3) + ((code >> 10) & 12);
        bool compression = (code & 0x4000) == 0;

        // A tabela do atc1441 dá largura × altura do canvas. Índices fora da tabela
        // deixam os campos como estavam no uploader; aqui ficam null.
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

        // TFT, EPA e EPA2 espelham; EPA1 não. O bit 0 (singleDoubleMirror) não é usado.
        bool mirror = display != DisplayKind.Epa1;

        return new DecodedType(code, resolution, size?.Width, size?.Height, display, colors, mirror, compression);
    }
}
