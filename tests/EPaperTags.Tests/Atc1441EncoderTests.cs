using EPaperTags.Core.Codec;
using EPaperTags.Core.Imaging;

namespace EPaperTags.Tests;

/// <summary>
/// Compares the encoder with the output of atc1441's original getPixelData, run in Node on the same images
/// (tools/vectors/gen-atc1441.mjs).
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

        // Same size, same header and same black layer.
        Assert.Equal(expected.Length, actual.Length);
        GoldenFiles.AssertSameBytes(expected[..blackEnd], actual[..blackEnd]);

        var ourRed = new List<byte>();
        for (int line = 0; line < lines; line++)
        {
            int start = blackEnd + line * lineSize;
            // The red lines have the same headers...
            Assert.Equal(expected[start..(start + 7)], actual[start..(start + 7)]);
            // ...but atc1441 sends zeros as their data, because it reads past the end of the black layer.
            Assert.All(expected[(start + 7)..(start + lineSize)], b => Assert.Equal(0, b));
            ourRed.AddRange(actual[(start + 7)..(start + lineSize)]);
        }

        // Our red layer has the red the image has.
        Assert.Contains(ourRed, b => b != 0);
    }

    /// <summary>Does what the uploader does: a canvas of the type's size, the mirror, getPixelData.</summary>
    private static byte[] EncodeLikeAtc1441(string code)
    {
        var decoded = TypeDecoder.Decode(Convert.ToUInt16(code, 16));
        int width = decoded.CanvasWidth!.Value;
        int height = decoded.CanvasHeight!.Value;

        var canvas = GoldenFiles.Image($"input-{width}x{height}.rgba", width, height);
        if (decoded.Mirror)
        {
            canvas = ImageTransforms.MirrorHorizontal(canvas);
        }

        var format = decoded.Compression ? PayloadFormat.Lines : PayloadFormat.Planes;
        return ImageEncoder.Encode(canvas, decoded.HasSecondColor, format);
    }
}
