using System.Globalization;
using Etiquetas.Core.Encoding;

namespace Etiquetas.Tests;

public class TypeDecoderTests
{
    [Fact]
    public void Decodes410BAs128x250EpaBwrWithoutCompression()
    {
        var decoded = TypeDecoder.Decode(0x410B);

        Assert.Equal(8, decoded.ResolutionIndex);
        Assert.Equal(128, decoded.CanvasWidth);
        Assert.Equal(250, decoded.CanvasHeight);
        Assert.Equal(DisplayKind.Epa, decoded.Display);
        Assert.Equal(ColorMode.BlackWhiteRed, decoded.Colors);
        Assert.True(decoded.Mirror);
        Assert.False(decoded.Compression);
    }

    [Fact]
    public void Decodes0032As128x296Epa1BwrWithCompression()
    {
        var decoded = TypeDecoder.Decode(0x0032);

        Assert.Equal(128, decoded.CanvasWidth);
        Assert.Equal(296, decoded.CanvasHeight);
        Assert.Equal(DisplayKind.Epa1, decoded.Display);
        Assert.Equal(ColorMode.BlackWhiteRed, decoded.Colors);
        Assert.False(decoded.Mirror);
        Assert.True(decoded.Compression);
    }

    [Fact]
    public void Decodes402BAs410BWith128x296()
    {
        var decoded = TypeDecoder.Decode(0x402B);

        Assert.Equal(1, decoded.ResolutionIndex);
        Assert.Equal(128, decoded.CanvasWidth);
        Assert.Equal(296, decoded.CanvasHeight);
        Assert.Equal(DisplayKind.Epa, decoded.Display);
        Assert.Equal(ColorMode.BlackWhiteRed, decoded.Colors);
        Assert.True(decoded.Mirror);
        Assert.False(decoded.Compression);
    }

    public static TheoryData<string> Atc1441Codes()
    {
        var data = new TheoryData<string>();
        foreach (var type in GoldenFiles.Atc1441Types())
        {
            data.Add(type.Tipo);
        }

        return data;
    }

    [Theory]
    [MemberData(nameof(Atc1441Codes))]
    public void MatchesTheOriginalDecodeTypes(string code)
    {
        var expected = GoldenFiles.Atc1441Types().Single(type => type.Tipo == code);
        var decoded = TypeDecoder.Decode(ushort.Parse(code, NumberStyles.HexNumber, CultureInfo.InvariantCulture));

        Assert.Equal(expected.Largura, decoded.CanvasWidth?.ToString(CultureInfo.InvariantCulture) ?? "");
        Assert.Equal(expected.Altura, decoded.CanvasHeight?.ToString(CultureInfo.InvariantCulture) ?? "");
        Assert.Equal(expected.Espelho, decoded.Mirror);
        Assert.Equal(expected.SegundaCor, decoded.HasSecondColor);
        Assert.Equal(expected.Compressao, decoded.Compression);
    }

    [Fact]
    public void PortraitCanvasIsDrawnLandscapeAndTurnedClockwise()
    {
        var profile = TypeDecoder.Decode(0x402B).ToProfile();

        Assert.Equal(296, profile.Width);
        Assert.Equal(128, profile.Height);
        Assert.Equal(270, profile.RotationCcw);
        Assert.True(profile.MirrorX);
        Assert.Equal(128, profile.ScanWidth);
        Assert.Equal(296, profile.ScanHeight);
        Assert.Equal(PayloadFormat.Planes, profile.Format);
        Assert.Equal(9472, profile.PayloadBytes);
    }

    [Fact]
    public void UnknownResolutionCannotBecomeAProfile()
    {
        Assert.Throws<NotSupportedException>(() => TypeDecoder.Decode(0xFFFF).ToProfile());
    }

    [Fact]
    public void CatalogUsesTheLow14BitsOfTheType()
    {
        var lookup = ProfileCatalog.ForType(0x410B);

        Assert.Contains("hass-ble-esl", lookup.Origin);
        Assert.Equal(250, lookup.Profile.Width);
        Assert.Equal(128, lookup.Profile.Height);
        Assert.Equal(122, lookup.Profile.VisibleHeight);
        Assert.Equal(270, lookup.Profile.RotationCcw);
        Assert.True(lookup.Profile.MirrorX);
    }

    [Fact]
    public void Catalog29InchBwrHasNoMirrorAndNoCompression()
    {
        var profile = ProfileCatalog.ForType(0x0033).Profile;

        Assert.Equal(296, profile.Width);
        Assert.Equal(90, profile.RotationCcw);
        Assert.False(profile.MirrorX);
        Assert.Equal(PayloadFormat.Planes, profile.Format);
        Assert.Equal(9472, profile.PayloadBytes);
    }

    [Fact]
    public void UnknownModelFallsBackToDecodeTypes()
    {
        var lookup = ProfileCatalog.ForType(0x402B);

        Assert.Contains("decodeTypes", lookup.Origin);
        Assert.Equal(296, lookup.Profile.Width);
    }

    [Fact]
    public void WithScanSizeKeepsRotationAndSwapsSides()
    {
        var profile = ProfileCatalog.ForType(0x410B).Profile.WithScanSize(128, 296);

        Assert.Equal(296, profile.Width);
        Assert.Equal(128, profile.Height);
        Assert.Equal(128, profile.VisibleHeight);
        Assert.Equal(270, profile.RotationCcw);
        Assert.Equal(9472, profile.PayloadBytes);
    }
}
