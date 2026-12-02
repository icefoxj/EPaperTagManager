using System.Buffers.Binary;
using EPaperTags.Core.Codec;
using EPaperTags.Core.Imaging;

namespace EPaperTags.Tests;

/// <summary>
/// Compares the whole path (landscape drawing → rotation → mirror → encoding) with the original code of
/// hass-ble-esl and gicisky-tag (tools/vectors/gen-references.py).
/// </summary>
public class ReferenceEncoderTests
{
    [Fact]
    public void Profile0033MatchesHassPlanes()
    {
        var profile = ProfileCatalog.ForType(0x0033).Profile;
        var drawing = GoldenFiles.Image("input-296x128.rgba", 296, 128);

        byte[] actual = ImageEncoder.Encode(ImageEncoder.ToScanCanvas(drawing, profile), profile);

        GoldenFiles.AssertSameBytes(GoldenFiles.Read("hass-0033-planes.bin"), actual);
    }

    [Fact]
    public void Profile0033InLinesMatchesHassLineBlocks()
    {
        var profile = ProfileCatalog.ForType(0x0033).Profile with { Format = PayloadFormat.Lines };
        var drawing = GoldenFiles.Image("input-296x128.rgba", 296, 128);

        byte[] actual = ImageEncoder.Encode(ImageEncoder.ToScanCanvas(drawing, profile), profile);

        GoldenFiles.AssertSameBytes(GoldenFiles.Read("hass-0033-lines.bin"), actual);
    }

    [Fact]
    public void Profile010BMatchesHassPlanes()
    {
        var profile = ProfileCatalog.ForType(0x410B).Profile;
        var drawing = GoldenFiles.Image("input-250x128.rgba", 250, 128);

        byte[] actual = ImageEncoder.Encode(ImageEncoder.ToScanCanvas(drawing, profile), profile);

        GoldenFiles.AssertSameBytes(GoldenFiles.Read("hass-010B-planes.bin"), actual);
    }

    [Fact]
    public void Profile010BMatchesTheGiciskyTagScanOrder()
    {
        // gicisky-tag draws 250×122 and pads each column to 16 bytes with zeros, which are black in the white
        // layer. To compare, the 6 bottom rows are black.
        var small = GoldenFiles.Image("input-250x122.rgba", 250, 122);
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

        // gicisky-tag makes one line per column of the drawing: 250 lines of 16 bytes.
        byte[] actual = ImageEncoder.LineBlocks(white, red, lines: 250, linePixels: 128);
        byte[] expected = GoldenFiles.Read("gicisky-250x122.bin");

        Assert.Equal(expected.Length, actual.Length);
        // Divergence no. 2: gicisky-tag does not count the header's 4 bytes in the size.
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
