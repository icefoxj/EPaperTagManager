using EPaperTags.Core.Advertising;

namespace EPaperTags.Tests;

public class AdvertisementTests
{
    [Fact]
    public void ParsesTheAtc1441Example()
    {
        // The help text of atc1441's uploader: "A01E810140 = 40A0".
        var adv = TagAdvertisement.Parse([0xA0, 0x1E, 0x81, 0x01, 0x40]);

        Assert.NotNull(adv);
        Assert.Equal(0x40A0, adv.TypeCode);
        Assert.Equal(0x00A0, adv.DeviceId);
        Assert.Equal(3.0, adv.BatteryVolts, 3);
        Assert.Equal(0x8101, adv.Firmware);
    }

    [Fact]
    public void DeviceIdDropsTheTopTwoBits()
    {
        var adv = TagAdvertisement.Parse([0x0B, 0x1D, 0x00, 0x00, 0x41]);

        Assert.Equal(0x410B, adv!.TypeCode);
        Assert.Equal(0x010B, adv.DeviceId);
    }

    [Fact]
    public void RejectsDataWithTheWrongLength()
    {
        Assert.Null(TagAdvertisement.Parse([0xA0, 0x1E, 0x81, 0x01]));
        Assert.Null(TagAdvertisement.Parse([0xA0, 0x1E, 0x81, 0x01, 0x40, 0x00]));
    }

    [Fact]
    public void TurnsTheTagNamesIntoAddresses()
    {
        Assert.Equal(0xFFFF_9294_3940UL, TagAddress.FromName("NEMR92943940"));
        Assert.Equal(0xFFFF_9212_9491UL, TagAddress.FromName("NEMR92129491"));
    }

    [Theory]
    [InlineData(null)]
    [InlineData("PICKSMART")]
    [InlineData("NEMR1234")]
    [InlineData("NEMR9294394G")]
    public void IgnoresNamesWithoutTheAddress(string? name)
    {
        Assert.Null(TagAddress.FromName(name));
    }

    [Fact]
    public void FormatsAndParsesAddresses()
    {
        Assert.Equal("FF:FF:92:94:39:40", TagAddress.Format(0xFFFF_9294_3940UL));
        Assert.Equal(0xFFFF_9294_3940UL, TagAddress.Parse("FF:FF:92:94:39:40"));
        Assert.Equal(0xFFFF_9294_3940UL, TagAddress.Parse("ff-ff-92-94-39-40"));
        Assert.Equal(0xFFFF_9294_3940UL, TagAddress.Parse("FFFF92943940"));
        Assert.Null(TagAddress.Parse("FF:FF:92"));
    }
}
