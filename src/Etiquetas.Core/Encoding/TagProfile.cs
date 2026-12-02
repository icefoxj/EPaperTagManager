namespace Etiquetas.Core.Encoding;

/// <summary>Cores do ecrã, pela mesma ordem do <c>decodeTypes</c> do atc1441.</summary>
public enum ColorMode
{
    BlackWhite = 0,
    BlackWhiteRed = 1,
    BlackWhiteYellow = 2,
    BlackWhiteRedYellow = 3,
}

/// <summary>Tipo de ecrã, pela mesma ordem do <c>decodeTypes</c> do atc1441.</summary>
public enum DisplayKind
{
    Tft = 0,
    Epa = 1,
    Epa1 = 2,
    Epa2 = 3,
}

/// <summary>Como as camadas vão embrulhadas no envio.</summary>
public enum PayloadFormat
{
    /// <summary>Camada branca seguida da vermelha, sem cabeçalho.</summary>
    Planes,

    /// <summary>
    /// Cabeçalho de 4 bytes e cada linha precedida de <c>75 n+7 n 00 00 00 00</c>
    /// (formato QuickLZ com a palavra de controlo a zero: os dados não são comprimidos).
    /// </summary>
    Lines,
}

/// <summary>
/// Tudo o que é preciso saber para desenhar e codificar uma imagem para uma etiqueta.
/// </summary>
/// <param name="Name">Descrição para mostrar ao utilizador.</param>
/// <param name="Width">Largura da imagem que se desenha (nas nossas etiquetas, o lado longo).</param>
/// <param name="Height">Altura da imagem que se desenha (o lado curto).</param>
/// <param name="RotationCcw">
/// Rotação aplicada ao desenho para obter o canvas de varrimento (0, 90, 180 ou 270°,
/// no sentido contrário ao dos ponteiros, como no hass-ble-esl).
/// </param>
/// <param name="MirrorX">Espelho horizontal depois da rotação.</param>
/// <param name="MirrorY">Espelho vertical depois da rotação.</param>
/// <param name="Colors">Cores do ecrã.</param>
/// <param name="Format">Formato do envio.</param>
/// <param name="VisibleHeight">Linhas do desenho que se veem de facto no ecrã (contadas a partir de cima).</param>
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

    /// <summary>Verdadeiro quando a rotação troca a largura com a altura.</summary>
    public bool IsSideways => RotationCcw % 180 != 0;

    /// <summary>Largura do canvas que é varrido linha a linha (os "Width" do uploader do atc1441).</summary>
    public int ScanWidth => IsSideways ? Height : Width;

    /// <summary>Altura do canvas que é varrido linha a linha (os "Height" do uploader do atc1441).</summary>
    public int ScanHeight => IsSideways ? Width : Height;

    /// <summary>Bytes de cada camada (1 bit por pixel).</summary>
    public int PlaneBytes => (ScanWidth * ScanHeight + 7) / 8;

    /// <summary>Número de camadas: 1 a preto e branco, 2 com a segunda cor.</summary>
    public int PlaneCount => HasSecondColor ? 2 : 1;

    /// <summary>Tamanho total dos dados enviados à etiqueta.</summary>
    public int PayloadBytes => Format == PayloadFormat.Planes
        ? PlaneBytes * PlaneCount
        : 4 + PlaneCount * ScanWidth * (7 + ScanHeight / 8);

    /// <summary>
    /// Devolve uma cópia com outro tamanho de canvas de varrimento (largura × altura, como os
    /// campos Width e Height do uploader do atc1441), mantendo a rotação, o espelho e as cores.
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
        $"{Name}: desenho {Width}×{Height}, canvas {ScanWidth}×{ScanHeight}, rotação {RotationCcw}°, " +
        $"espelho {(MirrorX ? "sim" : "não")}, {Colors}, {Format}, {PayloadBytes} bytes";
}
