using System.Buffers.Binary;
using Etiquetas.Core.Encoding;
using Etiquetas.Core.Imaging;

namespace Etiquetas.Tests;

/// <summary>
/// Compara o percurso completo (desenho deitado → rotação → espelho → codificação) com o
/// código original do hass-ble-esl e do gicisky-tag (tools/vetores/gerar-referencias.py).
/// </summary>
public class ReferenceEncoderTests
{
    [Fact]
    public void Profile0033MatchesHassPlanes()
    {
        var profile = ProfileCatalog.ForType(0x0033).Profile;
        var drawing = GoldenFiles.Image("entrada-296x128.rgba", 296, 128);

        byte[] actual = ImageEncoder.Encode(ImageEncoder.ToScanCanvas(drawing, profile), profile);

        GoldenFiles.AssertSameBytes(GoldenFiles.Read("hass-0033-planes.bin"), actual);
    }

    [Fact]
    public void Profile0033InLinesMatchesHassLineBlocks()
    {
        var profile = ProfileCatalog.ForType(0x0033).Profile with { Format = PayloadFormat.Lines };
        var drawing = GoldenFiles.Image("entrada-296x128.rgba", 296, 128);

        byte[] actual = ImageEncoder.Encode(ImageEncoder.ToScanCanvas(drawing, profile), profile);

        GoldenFiles.AssertSameBytes(GoldenFiles.Read("hass-0033-lines.bin"), actual);
    }

    [Fact]
    public void Profile010BMatchesHassPlanes()
    {
        var profile = ProfileCatalog.ForType(0x410B).Profile;
        var drawing = GoldenFiles.Image("entrada-250x128.rgba", 250, 128);

        byte[] actual = ImageEncoder.Encode(ImageEncoder.ToScanCanvas(drawing, profile), profile);

        GoldenFiles.AssertSameBytes(GoldenFiles.Read("hass-010B-planes.bin"), actual);
    }

    [Fact]
    public void Profile010BMatchesTheGiciskyTagScanOrder()
    {
        // O gicisky-tag desenha 250×122 e completa cada coluna até 16 bytes com zeros, que na
        // camada branca são preto. Para comparar, as 6 linhas de baixo ficam a preto.
        var small = GoldenFiles.Image("entrada-250x122.rgba", 250, 122);
        var drawing = RgbaImage.Filled(250, 128, Rgb.Black);
        for (int y = 0; y < 122; y++)
        {
            for (int x = 0; x < 250; x++)
            {
                drawing.SetPixel(x, y, small.GetPixel(x, y));
            }
        }

        var profile = ProfileCatalog.ForType(0x410B).Profile;
        var (white, red) = ImageEncoder.PackPlanes(ImageEncoder.ToScanCanvas(drawing, profile));

        // O gicisky-tag faz uma linha por cada coluna do desenho: 250 linhas de 16 bytes.
        byte[] actual = ImageEncoder.LineBlocks(white, red, lines: 250, linePixels: 128);
        byte[] expected = GoldenFiles.Read("gicisky-250x122.bin");

        Assert.Equal(expected.Length, actual.Length);
        // Divergência n.º 2: o gicisky-tag não conta os 4 bytes do cabeçalho no tamanho.
        Assert.Equal(
            BinaryPrimitives.ReadUInt32LittleEndian(expected) + 4,
            BinaryPrimitives.ReadUInt32LittleEndian(actual));
        GoldenFiles.AssertSameBytes(expected[4..], actual[4..]);
    }

    [Fact]
    public void WhiteDrawingForTagAIsAllWhiteAndNoRed()
    {
        var profile = ProfileCatalog.ForType(0x0033).Profile;
        var drawing = RgbaImage.Filled(296, 128, Rgb.White);

        byte[] payload = ImageEncoder.Encode(ImageEncoder.ToScanCanvas(drawing, profile), profile);

        Assert.Equal(9472, payload.Length);
        Assert.All(payload[..4736], b => Assert.Equal(0xFF, b));
        Assert.All(payload[4736..], b => Assert.Equal(0x00, b));
    }
}
