using Etiquetas.Core.Encoding;
using Etiquetas.Core.Imaging;

namespace Etiquetas.Tests;

/// <summary>
/// Compara o codificador com o resultado do getPixelData original do atc1441, corrido em
/// Node sobre as mesmas imagens (tools/vetores/gerar-atc1441.mjs).
/// </summary>
public class Atc1441EncoderTests
{
    [Theory]
    [InlineData("402B")]
    [InlineData("410B")]
    [InlineData("4109")]
    [InlineData("0030")]
    public void MatchesGetPixelDataByteForByte(string code)
    {
        byte[] expected = GoldenFiles.Read($"atc1441-{code}.bin");

        byte[] actual = EncodeLikeAtc1441(code);

        GoldenFiles.AssertSameBytes(expected, actual);
    }

    [Fact]
    public void MatchesGetPixelDataFor0032ExceptTheRedLayerBug()
    {
        const int lines = 128;
        const int lineBytes = 296 / 8;
        const int lineSize = 7 + lineBytes;
        const int blackEnd = 4 + lines * lineSize;
        byte[] expected = GoldenFiles.Read("atc1441-0032.bin");

        byte[] actual = EncodeLikeAtc1441("0032");

        // Mesmo tamanho, mesmo cabeçalho e mesma camada preta.
        Assert.Equal(expected.Length, actual.Length);
        GoldenFiles.AssertSameBytes(expected[..blackEnd], actual[..blackEnd]);

        var ourRed = new List<byte>();
        for (int line = 0; line < lines; line++)
        {
            int start = blackEnd + line * lineSize;
            // Os cabeçalhos das linhas vermelhas são iguais...
            Assert.Equal(expected[start..(start + 7)], actual[start..(start + 7)]);
            // ...mas o atc1441 manda zeros nos dados, porque lê para lá do fim da camada preta.
            Assert.All(expected[(start + 7)..(start + lineSize)], b => Assert.Equal(0, b));
            ourRed.AddRange(actual[(start + 7)..(start + lineSize)]);
        }

        // A nossa camada vermelha tem o vermelho que a imagem tem.
        Assert.Contains(ourRed, b => b != 0);
    }

    /// <summary>Faz o mesmo que o uploader: canvas do tamanho do tipo, espelho, getPixelData.</summary>
    private static byte[] EncodeLikeAtc1441(string code)
    {
        var decoded = TypeDecoder.Decode(Convert.ToUInt16(code, 16));
        int width = decoded.CanvasWidth!.Value;
        int height = decoded.CanvasHeight!.Value;

        var canvas = GoldenFiles.Image($"entrada-{width}x{height}.rgba", width, height);
        if (decoded.Mirror)
        {
            canvas = ImageTransforms.MirrorHorizontal(canvas);
        }

        var format = decoded.Compression ? PayloadFormat.Lines : PayloadFormat.Planes;
        return ImageEncoder.Encode(canvas, decoded.HasSecondColor, format);
    }
}
