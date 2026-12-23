using EPaperTags.Core.Advertising;
using EPaperTags.Core.Codec;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using EPaperTags.Core.Protocol;
using EPaperTags.Core.Registry;
using EPaperTags.Core.Rendering;

namespace EPaperTags.Tests;

/// <summary>The pictures of the reference vectors, as the generator draws them (tools/vectors/gen-references.py).</summary>
internal static class XteVectors
{
    public static TagProfile Psj213 => XteCatalog.ByName("PSJ-213")!.Profile;

    /// <summary>White; black 10..119 × 10..59; red 130..239 × 20..109; a black row at y = 100 outside the red box.</summary>
    public static RgbaImage Bands()
    {
        var image = RgbaImage.Filled(250, 122, Rgb.White);
        for (int x = 0; x < 250; x++)
        {
            for (int y = 0; y < 122; y++)
            {
                if (x is >= 10 and < 120 && y is >= 10 and < 60)
                {
                    image.SetPixel(x, y, Rgb.Black);
                }
                else if (x is >= 130 and < 240 && y is >= 20 and < 110)
                {
                    image.SetPixel(x, y, Rgb.Red);
                }
                else if (y == 100)
                {
                    image.SetPixel(x, y, Rgb.Black);
                }
            }
        }

        return image;
    }

    /// <summary>The bands, then yellow 10..119 × 66..95 and a yellow row at y = 112: all four colours.</summary>
    public static RgbaImage BandsBwry()
    {
        var image = Bands();
        for (int x = 0; x < 250; x++)
        {
            for (int y = 0; y < 122; y++)
            {
                if ((x is >= 10 and < 120 && y is >= 66 and < 96) || y == 112)
                {
                    image.SetPixel(x, y, Rgb.Yellow);
                }
            }
        }

        return image;
    }

    /// <summary><see cref="BandsBwry"/> as a design: rectangles in the four inks.</summary>
    public static Design BandsBwryDesign()
    {
        var d = new Design(250, 122);
        d.Elements.Add(new RectElement { X = 10, Y = 10, W = 110, H = 50, Fill = Paint.Black, Stroke = Paint.None });
        d.Elements.Add(new RectElement { X = 0, Y = 100, W = 250, H = 1, Fill = Paint.Black, Stroke = Paint.None });
        d.Elements.Add(new RectElement { X = 130, Y = 20, W = 110, H = 90, Fill = Paint.Red, Stroke = Paint.None });
        d.Elements.Add(new RectElement { X = 10, Y = 66, W = 110, H = 30, Fill = Paint.Yellow, Stroke = Paint.None });
        d.Elements.Add(new RectElement { X = 0, Y = 112, W = 250, H = 1, Fill = Paint.Yellow, Stroke = Paint.None });
        return d;
    }

    public static byte[] Hex(string hex) => Convert.FromHexString(hex.Replace(" ", ""));
}

/// <summary>
/// The Poshiji (XTE) picture against hass-ble-esl's own output (testdata/vectors/hass-xte-*), and the test values of
/// its tests (tests/components/ble_esl/test_xte_wire.py).
/// </summary>
public class XteEncoderTests
{
    [Theory]
    [InlineData("hass-xte-psj213", "585445010b2a0100003bee")]
    [InlineData("hass-xte-psj213-bands", "585445010b720100000b66")]
    [InlineData("hass-xte-psj213-bwry", "585445010b180100001106")]
    public void ThePsj213PictureMatchesHassBleEsl(string stem, string startCommand)
    {
        var profile = XteVectors.Psj213;
        var drawing = stem.EndsWith("bands", StringComparison.Ordinal) ? XteVectors.Bands()
            : stem.EndsWith("bwry", StringComparison.Ordinal) ? XteVectors.BandsBwry()
            : GoldenFiles.Image("input-250x122.rgba", 250, 122);

        var scan = ImageEncoder.ToScanCanvas(drawing, profile);
        Assert.Equal((122, 250), (scan.Width, scan.Height));

        byte[] pixels = XteEncoder.PackPixels(scan);
        GoldenFiles.AssertSameBytes(GoldenFiles.Read($"{stem}-pixels.bin"), pixels);
        Assert.Equal(profile.PayloadBytes, pixels.Length);

        byte[] obj = ImageEncoder.Encode(scan, profile);
        GoldenFiles.AssertSameBytes(GoldenFiles.Read($"{stem}-object.bin"), obj);

        byte[] blocks = [.. XtePackets.Blocks(obj).SelectMany(b => b)];
        GoldenFiles.AssertSameBytes(GoldenFiles.Read($"{stem}-blocks.bin"), blocks);

        Assert.Equal(XteVectors.Hex(startCommand), XtePackets.Start(obj.Length));
    }

    [Fact]
    public void TheObjectComesApartIntoTheSamePixels()
    {
        var scan = ImageEncoder.ToScanCanvas(XteVectors.Bands(), XteVectors.Psj213);
        byte[] obj = XteEncoder.Encode(scan);

        var image = XteEncoder.ParseObject(obj);

        Assert.Equal((122, 250), (image.Width, image.Height));
        Assert.Equal(XteEncoder.PackPixels(scan), image.Pixels);
        // The drawing's top-left corner is white; turned 90° counter-clockwise it is the bottom-left of the buffer.
        Assert.Equal(XteEncoder.White, XteEncoder.CodeAt(image, 0, 249));
        // Drawing (135, 25) is red: in the buffer, x = 25, y = 249 − 135.
        Assert.Equal(XteEncoder.Red, XteEncoder.CodeAt(image, 25, 249 - 135));
        Assert.Equal(XteEncoder.Black, XteEncoder.CodeAt(image, 15, 249 - 15));
    }

    [Fact]
    public void ThePixelCodesFollowTheInkRules()
    {
        Assert.Equal(XteEncoder.Yellow, XteEncoder.Code(new Rgb(255, 255, 0)));
        Assert.Equal(XteEncoder.White, XteEncoder.Code(new Rgb(255, 255, 200)));
        Assert.Equal(XteEncoder.Red, XteEncoder.Code(new Rgb(200, 40, 40)));
        Assert.Equal(XteEncoder.Black, XteEncoder.Code(new Rgb(60, 60, 60)));
        Assert.Equal(XteEncoder.White, XteEncoder.Code(Rgb.White));
    }

    [Fact]
    public void ADesignInTheFourInksIsSentLikeHassBleEsl()
    {
        var profile = XteVectors.Psj213;
        var drawn = DesignRenderer.RenderForProfile(XteVectors.BandsBwryDesign(), profile);

        Assert.Contains(Ink.Yellow, drawn.Pixels);
        GoldenFiles.AssertSameBytes(GoldenFiles.Read("hass-xte-psj213-bwry-object.bin"), ImageEncoder.EncodeDrawing(drawn, profile));
    }

    [Fact]
    public void RunsSplitAt255AndRoundTrip()
    {
        byte[] data = [.. Enumerable.Repeat((byte)0x55, 256), 0xAA, 0xAA];
        Assert.Equal(XteVectors.Hex("ff55015502aa"), XteEncoder.RunLength(data));
        Assert.Empty(XteEncoder.RunLength([]));

        byte[] raw = [.. Enumerable.Range(0, 256 * 120).Select(i => (byte)i)];
        Assert.Equal(raw, XteEncoder.RunLengthDecode(XteEncoder.RunLength(raw)));
    }

    [Fact]
    public void TheHalvesAreCodedApart()
    {
        byte[] obj = XteEncoder.ImageObject([.. Enumerable.Repeat((byte)0xAA, 30000)], 400, 300);

        // hass-ble-esl: each 15000-byte half is 58 runs of 255 and one of 210.
        byte[] half = [.. Enumerable.Repeat(XteVectors.Hex("ffaa"), 58).SelectMany(b => b), .. XteVectors.Hex("d2aa")];
        byte[] both = [.. half, .. half];
        Assert.Equal(both, obj[38..]);
        Assert.Equal("XTEK"u8.ToArray(), obj[..4]);
        Assert.Equal(XteVectors.Hex("01000000110000000000000000"), obj[12..25]);
        Assert.Equal(XteVectors.Hex("000001900000012c01"), obj[25..34]);
        Assert.Equal(XteVectors.Hex("000000ec"), obj[34..38]);
        Assert.Equal(obj.Length, (obj[8] << 24) | (obj[9] << 16) | (obj[10] << 8) | obj[11]);
    }

    [Fact]
    public void RowsArePaddedToWholeBytes()
    {
        // 122-pixel rows take 31 bytes.
        Assert.Equal(31, XteEncoder.RowBytes(122));
        Assert.Equal(7750, XteVectors.Psj213.PayloadBytes);
        Assert.Throws<ArgumentException>(() => XteEncoder.ImageObject(new byte[7625], 122, 250));
    }

    [Fact]
    public void ABrokenObjectIsRefused()
    {
        byte[] obj = XteEncoder.Encode(ImageEncoder.ToScanCanvas(XteVectors.Bands(), XteVectors.Psj213));
        obj[^1] ^= 0x01;

        Assert.Throws<InvalidDataException>(() => XteEncoder.ParseObject(obj));
    }

    [Fact]
    public void ADesignRendersAndEncodesForThePsj213()
    {
        var profile = XteVectors.Psj213;
        var design = Templates.Load("status");

        var bitmap = DesignRenderer.RenderForProfile(design, profile, new Dictionary<string, string> { ["percent"] = "47" });
        byte[] obj = ImageEncoder.EncodeDrawing(bitmap, profile);

        Assert.Equal((250, 122), (bitmap.Width, bitmap.Height));
        var image = XteEncoder.ParseObject(obj);
        Assert.Equal(7750, image.Pixels.Length);
        Assert.Contains(image.Pixels, b => b != 0x55);
    }
}

/// <summary>The XTE frames, advertisement, catalogue and types.</summary>
public class XtePacketTests
{
    [Fact]
    public void CommandsMatchTheCapture()
    {
        Assert.Equal(XteVectors.Hex("585445010b2d0100002804"), XtePackets.Start(10244));
        Assert.Equal(XteVectors.Hex("5854450108040400"), XtePackets.End());
    }

    [Fact]
    public void BlocksCarryCountNumberAndChecksum()
    {
        byte[] obj = [.. Enumerable.Range(0, 256 * 40).Select(i => (byte)i), .. "test"u8.ToArray()];

        var blocks = XtePackets.Blocks(obj);

        int[] lengths = [.. Enumerable.Repeat(1220, 8), 565];
        Assert.Equal(lengths, blocks.Select(b => b.Length));
        Assert.Equal(obj, blocks.SelectMany(b => b[9..]));
        for (int i = 0; i < blocks.Count; i++)
        {
            var b = blocks[i];
            Assert.Equal("XTE\u0002"u8.ToArray(), b[..4]);
            Assert.Equal(b.Length, b[4] << 8 | b[5]);
            Assert.Equal(XtePackets.Checksum(b.AsSpan(7)), b[6]);
            Assert.Equal(new byte[] { 9, (byte)i }, b[7..9]);
        }

        byte[] raw = [.. Enumerable.Range(0, 30000).Select(i => (byte)i)];
        byte[] big = XteEncoder.ImageObject(raw, 400, 300);
        Assert.Equal(60038, big.Length);
        Assert.Equal(50, XtePackets.Blocks(big).Count);
    }

    [Fact]
    public void RepliesAreCheckedStrictly()
    {
        Assert.True(XtePackets.IsReply(XtePackets.Reply([0x01, 0xFF, 0xBD]), XtePackets.StartReply));
        Assert.False(XtePackets.IsReply([0xFF, 0x01], XtePackets.StartReply));

        Assert.Throws<TagProtocolException>(() => XtePackets.IsReply(XtePackets.Reply([0x04, 0x01]), XtePackets.EndReply));

        byte[] badSum = XtePackets.Reply([0x04, 0xFF]);
        badSum[5] ^= 0x01;
        Assert.Throws<TagProtocolException>(() => XtePackets.ReplyBody(badSum));
        Assert.Throws<TagProtocolException>(() => XtePackets.ReplyBody("XTE\u0004\u0007"u8));
        Assert.Throws<TagProtocolException>(() => XtePackets.ReplyBody([.. "XTE\u0004"u8, 0x20, 0x00, 0x00]));
    }

    [Theory]
    [InlineData("fd024002009a64060102ffff1a", 154, "4.0.2", 100)]
    [InlineData("fd024001009c64060102ffff1a", 156, "4.0.1", 100)]
    [InlineData("fd024002008c5f060102ffff1c", 140, "4.0.2", 95)]
    [InlineData("0402400300996406ff01ffff1c", 153, "4.0.3", 100)]
    [InlineData("fd024103009905060102ffff1b", 153, "4.1.3", 5)]
    // The two PSJ-213 of this project (2026-12-23).
    [InlineData("FD024002008C63060102FFFF1B", 140, "4.0.2", 99)]
    [InlineData("FD024002008C64060102FFFF1C", 140, "4.0.2", 100)]
    public void ParsesCapturedAdvertisements(string hex, int device, string firmware, int battery)
    {
        var adv = XteAdvertisement.Parse(XteVectors.Hex(hex));

        Assert.NotNull(adv);
        Assert.Equal((device, firmware, battery), (adv.DeviceNumber, adv.Firmware, adv.BatteryPercent));
        Assert.NotNull(XteCatalog.ByDeviceNumber(device));
    }

    [Fact]
    public void ReadsEveryField()
    {
        var adv = XteAdvertisement.Parse(XteVectors.Hex("fd024002009964060102ffff1e"))!;

        Assert.Equal((0xFD, 2, "4.0.2", 153, 100, 0, 6),
            ((int)adv.RecordType, (int)adv.HardwareRevision, adv.Firmware, adv.DeviceNumber, adv.BatteryPercent, adv.ChipType, adv.TxPower));
        Assert.Equal(100, XteAdvertisement.Parse(XteVectors.Hex("fd02400200 99 ff 06"))!.BatteryPercent);
    }

    [Theory]
    [InlineData("")]
    [InlineData("ff01")]
    [InlineData("fd0240020099")]
    [InlineData("00024002009964060102ffff1e")]
    [InlineData("00000000000000000000000000")]
    public void RejectsOtherPayloads(string hex)
    {
        Assert.Null(XteAdvertisement.Parse(XteVectors.Hex(hex)));
    }

    [Theory]
    [InlineData(0xB9B9_0018_3937UL, "37391800B9B9")]
    [InlineData(0x4DBD_1018_3937UL, "37391810BD4D")]
    [InlineData(0x1C59_1016_3937UL, "37391610591C")]
    [InlineData(0x37AD_1019_3937UL, "37391910AD37")]
    public void ANameIsTheAddressReversed(ulong address, string name)
    {
        Assert.Equal(name, XteAdvertisement.NameFromAddress(address));
        Assert.Equal(address, XteAdvertisement.AddressFromName(name));
        Assert.Equal(address, XteAdvertisement.AddressFromName(name.ToLowerInvariant()));
    }

    [Fact]
    public void TheCatalogueKnowsThePsj213()
    {
        var model = XteCatalog.ByDeviceNumber(140)!;

        Assert.Equal("PSJ-213", model.Name);
        Assert.Same(model, XteCatalog.ByName("psj213"));
        Assert.Equal((250, 122, 90), (model.Profile.Width, model.Profile.Height, model.Profile.RotationCcw));
        Assert.Equal(TagProtocol.Xte, model.Profile.Protocol);
        Assert.True(model.Profile.HasSecondColor);
        Assert.Contains("another layout", Assert.Throws<NotSupportedException>(() => XteCatalog.ForDeviceNumber(97)).Message);
        Assert.Contains("141", Assert.Throws<NotSupportedException>(() => XteCatalog.ForDeviceNumber(141)).Message);
    }

    [Theory]
    [InlineData("PSJ-213", TagProtocol.Xte, 140, "PSJ-213")]
    [InlineData("psj213", TagProtocol.Xte, 140, "PSJ-213")]
    [InlineData("XTE 97", TagProtocol.Xte, 97, "XTE 97")]
    [InlineData("0033", TagProtocol.PickSmart, 0x0033, "0033")]
    [InlineData("0x410b", TagProtocol.PickSmart, 0x410B, "410B")]
    public void ParsesTypes(string text, TagProtocol protocol, int code, string written)
    {
        var type = TagType.Parse(text);

        Assert.Equal(new TagType(protocol, code), type);
        Assert.Equal(written, type!.Value.ToString());
        Assert.Equal(type, TagType.Parse(written));
    }

    [Theory]
    [InlineData(null)]
    [InlineData("")]
    [InlineData("PSJ-999")]
    [InlineData("XTE")]
    [InlineData("zz")]
    public void RefusesOtherTypes(string? text)
    {
        Assert.Null(TagType.Parse(text));
    }
}

/// <summary>Poshiji tags in the tag list and the profile choice.</summary>
public class XteRegistryTests
{
    [Fact]
    public void ATagListedAsPsj213GetsItsProfileAndAddress()
    {
        var entry = new TagEntry("37391610591C", "Poshiji 2.13\"", "PSJ-213");

        var (profile, origin) = TagRegistry.ResolveProfile(entry, null);

        Assert.Equal(TagProtocol.Xte, profile.Protocol);
        Assert.Equal((250, 122), (profile.Width, profile.Height));
        Assert.Contains("PSJ-213", origin);
        Assert.Equal(0x1C59_1016_3937UL, entry.BluetoothAddress);
        Assert.Null(entry.TypeCode);
    }

    [Fact]
    public void TheAdvertisementGivesTheTypeWhenTheListDoesNot()
    {
        var xte = XteAdvertisement.Parse(XteVectors.Hex("FD024002008C63060102FFFF1B"));

        var (profile, origin) = TagRegistry.ResolveProfile(null, TagRegistry.AdvertisedType(null, xte));

        Assert.Equal("PSJ-213 2.13\" BWRY 250×122", profile.Name);
        Assert.Contains("advertisement", origin);
    }

    [Fact]
    public void AnUnsupportedPoshijiTagIsRefused()
    {
        Assert.Throws<NotSupportedException>(() => TagRegistry.ResolveProfile(null, TagType.Xte(106)));
    }

    [Fact]
    public void PickSmartEntriesAreUnchanged()
    {
        var entry = TagRegistry.BuiltIn[0];

        var (profile, origin) = TagRegistry.ResolveProfile(entry, null);

        Assert.Equal(TagProtocol.PickSmart, profile.Protocol);
        Assert.Equal((ushort)0x0033, entry.TypeCode);
        Assert.Equal(0xFFFF_9294_3940UL, entry.BluetoothAddress);
        Assert.StartsWith("type 0x0033 from the tag list", origin);

        // A hex-looking name on a PickSmart entry is not read as a Poshiji address.
        Assert.Null(new TagEntry("37391610591C", null, "0033").BluetoothAddress);
    }

    [Fact]
    public void TheListKeepsThePoshijiType()
    {
        var registry = TagRegistry.Parse("""{ "tags": { "37391610591C": { "type": "PSJ-213" } } }""");

        var again = TagRegistry.Parse(registry.ToJson());

        Assert.Equal("PSJ-213", again.Find("37391610591c")!.Type);
        Assert.Equal(TagType.Xte(140), again.Find("37391610591C")!.ParsedType);
    }
}

/// <summary>The XTE upload against the simulated Poshiji tag.</summary>
public class XteUploaderTests
{
    private static readonly XteUploadOptions Fast = new()
    {
        NotifySettle = TimeSpan.Zero,
        ReplyTimeout = TimeSpan.FromMilliseconds(300),
    };

    private static byte[] Picture() => XteEncoder.Encode(ImageEncoder.ToScanCanvas(XteVectors.Bands(), XteVectors.Psj213));

    [Fact]
    public async Task SendsThePictureInBlocks()
    {
        var tag = new SimulatedXteTag();
        byte[] obj = GoldenFiles.Read("hass-xte-psj213-object.bin");
        var reports = new List<UploadProgress>();

        var result = await new XteUploader(tag, Fast).UploadAsync(obj, new SyncProgress<UploadProgress>(reports.Add));

        Assert.Equal(13, result.PartCount);
        Assert.Equal(obj, tag.Received);
        Assert.Equal(GoldenFiles.Read("hass-xte-psj213-pixels.bin"), tag.Image!.Pixels);
        Assert.Equal(XtePackets.Start(obj.Length), tag.Frames[0]);
        Assert.Equal(XtePackets.End(), tag.Frames[^1]);
        Assert.Equal(GoldenFiles.Read("hass-xte-psj213-blocks.bin"), tag.Frames.Skip(1).SkipLast(1).SelectMany(f => f));
        Assert.All(tag.Written, w => Assert.True(w.Data.Length <= 244));
        Assert.Equal(Enumerable.Range(0, 13), reports.Select(r => r.Part));
    }

    [Fact]
    public async Task ASmallLinkWritesSmallerPieces()
    {
        var tag = new SimulatedXteTag(new SimulatedXteTagOptions { MaxWriteSize = 20 });

        await new XteUploader(tag, Fast).UploadAsync(Picture());

        Assert.NotNull(tag.Image);
        Assert.All(tag.Written, w => Assert.True(w.Data.Length <= 20));
    }

    [Fact]
    public async Task TheSlowModeWrites182BytesAtATime()
    {
        var tag = new SimulatedXteTag();
        var slow = new XteUploadOptions
        {
            NotifySettle = TimeSpan.Zero,
            ReplyTimeout = Fast.ReplyTimeout,
            MaxChunk = XteUploadOptions.Slow.MaxChunk,
            ChunkGap = TimeSpan.FromMilliseconds(1),
        };

        await new XteUploader(tag, slow).UploadAsync(Picture());

        Assert.Equal(182, tag.Written.Max(w => w.Data.Length));
        Assert.Equal(182, XteUploadOptions.Slow.MaxChunk);
        Assert.Equal(TimeSpan.FromMilliseconds(30), XteUploadOptions.Slow.ChunkGap);
    }

    [Fact]
    public async Task ALinkUnder20BytesIsRefused()
    {
        var tag = new SimulatedXteTag(new SimulatedXteTagOptions { MaxWriteSize = 19 });

        await Assert.ThrowsAsync<TagProtocolException>(() => new XteUploader(tag, Fast).UploadAsync(Picture()));
        Assert.Empty(tag.Written);
    }

    [Fact]
    public async Task OtherNotificationsAreIgnored()
    {
        var tag = new SimulatedXteTag(new SimulatedXteTagOptions { Noise = true });

        await new XteUploader(tag, Fast).UploadAsync(Picture());

        Assert.NotNull(tag.Image);
    }

    [Fact]
    public async Task ALostBlockFailsTheEnd()
    {
        var tag = new SimulatedXteTag(new SimulatedXteTagOptions { LoseBlock = 1 });

        var error = await Assert.ThrowsAsync<TagProtocolException>(() => new XteUploader(tag, Fast).UploadAsync(Picture()));

        Assert.Contains("04 01", error.Message);
        Assert.Contains("blocks missing", tag.Problem);
        Assert.Null(tag.Image);
    }

    [Fact]
    public async Task AnUnexpectedStartReplyStops()
    {
        var tag = new SimulatedXteTag(new SimulatedXteTagOptions { StartReplyBody = [0x01, 0x00] });

        var error = await Assert.ThrowsAsync<TagProtocolException>(() => new XteUploader(tag, Fast).UploadAsync(Picture()));

        Assert.Contains("01 00", error.Message);
        Assert.Single(tag.Frames);
    }

    [Fact]
    public async Task ASilentTagTimesOut()
    {
        var tag = new SimulatedXteTag(new SimulatedXteTagOptions { Silent = true });

        var error = await Assert.ThrowsAsync<TagProtocolException>(() => new XteUploader(tag, Fast).UploadAsync(Picture()));

        Assert.Contains("start command", error.Message);
    }

    [Fact]
    public void TheFactoryPicksTheUploader()
    {
        Assert.IsType<XteUploader>(TagUploader.Create(TagProtocol.Xte, new SimulatedXteTag()));
        Assert.IsType<ImageUploader>(TagUploader.Create(TagProtocol.PickSmart, new SimulatedTag()));
    }

    /// <summary>Reports at once, in order (Progress&lt;T&gt; posts them).</summary>
    private sealed class SyncProgress<T>(Action<T> action) : IProgress<T>
    {
        public void Report(T value) => action(value);
    }
}
