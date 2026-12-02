using System.Buffers.Binary;
using Etiquetas.Core.Imaging;

namespace Etiquetas.Core.Encoding;

/// <summary>
/// Transforma o desenho nos bytes que a etiqueta espera.
/// </summary>
public static class ImageEncoder
{
    /// <summary>Byte que abre cada linha no formato <see cref="PayloadFormat.Lines"/>.</summary>
    public const byte LineHeader = 0x75;

    /// <summary>
    /// Roda e espelha o desenho para obter o canvas de varrimento, pela mesma ordem do
    /// <c>scan_order</c> do hass-ble-esl: primeiro a rotação, depois os espelhos.
    /// </summary>
    public static RgbaImage ToScanCanvas(RgbaImage drawing, TagProfile profile)
    {
        if (drawing.Width != profile.Width || drawing.Height != profile.Height)
        {
            throw new ArgumentException(
                $"O desenho tem {drawing.Width}×{drawing.Height}, mas o perfil espera {profile.Width}×{profile.Height}.",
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

    /// <summary>Codifica um canvas de varrimento com as opções do perfil.</summary>
    public static byte[] Encode(RgbaImage scan, TagProfile profile)
    {
        if (profile.Colors == ColorMode.BlackWhiteRedYellow)
        {
            throw new NotSupportedException("As etiquetas de 4 cores (BWRY) usam outro formato, que este programa não suporta.");
        }

        if (scan.Width != profile.ScanWidth || scan.Height != profile.ScanHeight)
        {
            throw new ArgumentException(
                $"O canvas tem {scan.Width}×{scan.Height}, mas o perfil espera {profile.ScanWidth}×{profile.ScanHeight}.",
                nameof(scan));
        }

        return Encode(scan, profile.HasSecondColor, profile.Format);
    }

    /// <summary>
    /// Codifica um canvas exatamente como o <c>getPixelData</c> do atc1441, com duas
    /// diferenças intencionais no formato por linhas: a camada vermelha é a verdadeira
    /// (o atc1441 envia zeros) e a altura tem de ser múltipla de 8.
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
    /// Percorre os pixels pela ordem da memória (linha a linha) e monta as duas camadas,
    /// com o bit mais significativo primeiro. Camada branca: 1 = branco. Camada vermelha:
    /// 1 = vermelho. Um último byte incompleto fica com zeros à direita.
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
    /// Formato por linhas: 4 bytes com o tamanho total (uint32 LE, incluindo estes 4 bytes,
    /// como o atc1441, o hass-ble-esl e o OpenEPaperLink) e, para cada camada, uma linha
    /// <c>75 n+7 n 00 00 00 00</c> + n bytes por cada uma das <paramref name="lines"/> linhas.
    /// </summary>
    public static byte[] LineBlocks(byte[] white, byte[]? red, int lines, int linePixels)
    {
        if (linePixels % 8 != 0)
        {
            throw new NotSupportedException($"O formato por linhas precisa de linhas com múltiplos de 8 pixels (estas têm {linePixels}).");
        }

        int lineBytes = linePixels / 8;
        if (lineBytes + 7 > byte.MaxValue)
        {
            throw new NotSupportedException($"Linhas de {lineBytes} bytes não cabem no cabeçalho de 1 byte.");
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
                pos += 4; // palavra de controlo QuickLZ a zero: só literais
                Array.Copy(plane, line * lineBytes, output, pos, lineBytes);
                pos += lineBytes;
            }
        }

        BinaryPrimitives.WriteUInt32LittleEndian(output, (uint)output.Length);
        return output;
    }
}
