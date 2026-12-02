using Etiquetas.Core.Protocol;

namespace Etiquetas.Tests;

/// <summary>Testa a sequência de envio contra a etiqueta simulada.</summary>
public class ImageUploaderTests
{
    // Tempos curtos, para os testes não demorarem.
    private static readonly UploadOptions Fast = new()
    {
        NotifySettle = TimeSpan.Zero,
        StartProbeTimeout = TimeSpan.FromMilliseconds(50),
        ReplyTimeout = TimeSpan.FromMilliseconds(300),
        ResendBackoff = TimeSpan.Zero,
    };

    private static byte[] Payload(int size)
    {
        var data = new byte[size];
        new Random(42).NextBytes(data);
        return data;
    }

    [Fact]
    public async Task SendsTheTagAImageIn40Parts()
    {
        var tag = new SimulatedTag();
        byte[] payload = Payload(9472);

        var result = await new ImageUploader(tag, Fast).UploadAsync(payload);

        Assert.Equal(40, result.PartCount);
        Assert.Equal(240, result.PartSize);
        Assert.Equal(0, result.Resends);
        Assert.Equal(payload, tag.Received!);
        Assert.Equal(112, tag.PartLengths[^1]);

        Assert.Equal([0x01], tag.Written[0].Data);
        Assert.Equal([0x02, 0x00, 0x25, 0x00, 0x00, 0x00, 0x00, 0x00], tag.Written[1].Data);
        Assert.Equal([0x03], tag.Written[2].Data);
        Assert.All(tag.Written.Skip(3), packet => Assert.Equal("FEF2", packet.Target));
        Assert.Equal([0x27, 0x00, 0x00, 0x00], tag.Written[^1].Data[..4]); // parte 39
    }

    [Fact]
    public async Task TriesTheStartCommandAgainWhenTheFirstIsIgnored()
    {
        var tag = new SimulatedTag(new SimulatedTagOptions { DropFirstStart = true });
        byte[] payload = Payload(1000);

        await new ImageUploader(tag, Fast).UploadAsync(payload);

        Assert.Equal(2, tag.Written.Count(packet => packet.Data is [0x01]));
        Assert.Equal(payload, tag.Received!);
    }

    [Fact]
    public async Task ResendsAPartTheTagAsksForAgain()
    {
        var tag = new SimulatedTag(new SimulatedTagOptions { RepeatPart = 5 });
        byte[] payload = Payload(9472);

        var result = await new ImageUploader(tag, Fast).UploadAsync(payload);

        Assert.Equal(1, result.Resends);
        Assert.Equal(41, result.Sends);
        Assert.Equal(payload, tag.Received!);
    }

    [Fact]
    public async Task GivesUpWhenTheSamePartIsRequestedTooOften()
    {
        var tag = new SimulatedTag(new SimulatedTagOptions { RepeatPart = 5, RepeatCount = 10 });

        var error = await Assert.ThrowsAsync<TagProtocolException>(() => new ImageUploader(tag, Fast).UploadAsync(Payload(9472)));

        Assert.Contains("parte 5", error.Message);
    }

    [Fact]
    public async Task ReportsTheErrorCodeFromTheTag()
    {
        var tag = new SimulatedTag(new SimulatedTagOptions { ErrorAtPart = 3, ErrorCode = 0x07 });

        var error = await Assert.ThrowsAsync<TagProtocolException>(() => new ImageUploader(tag, Fast).UploadAsync(Payload(9472)));

        Assert.Contains("05 07", error.Message);
    }

    [Fact]
    public async Task ReportsATagThatNeverAnswers()
    {
        var tag = new SimulatedTag(new SimulatedTagOptions { Silent = true });

        var error = await Assert.ThrowsAsync<TagProtocolException>(() => new ImageUploader(tag, Fast).UploadAsync(Payload(100)));

        Assert.Contains("comando 01", error.Message);
        Assert.Equal(3, tag.Written.Count);
    }

    [Fact]
    public async Task RejectsAnEarlyEndOfTransfer()
    {
        var tag = new SimulatedTag(new SimulatedTagOptions { DoneAfterPart = 10 });

        var error = await Assert.ThrowsAsync<TagProtocolException>(() => new ImageUploader(tag, Fast).UploadAsync(Payload(9472)));

        Assert.Contains("05 08", error.Message);
    }

    [Fact]
    public async Task RejectsAnMtuThatIsTooSmall()
    {
        var tag = new SimulatedTag(new SimulatedTagOptions { MaxWriteSize = 100 });

        var error = await Assert.ThrowsAsync<TagProtocolException>(() => new ImageUploader(tag, Fast).UploadAsync(Payload(9472)));

        Assert.Contains("MTU", error.Message);
    }

    [Fact]
    public void ParsesTheTagReplies()
    {
        Assert.Equal(new StartReply(244), TagReply.Parse([0x01, 0xF4, 0x00]));
        Assert.Equal(new SizeReply(0), TagReply.Parse([0x02, 0x00]));
        Assert.Equal(new PartRequest(39), TagReply.Parse([0x05, 0x00, 0x27, 0x00, 0x00, 0x00]));
        Assert.IsType<TransferDone>(TagReply.Parse([0x05, 0x08]));
        Assert.Equal(new TransferError(3), TagReply.Parse([0x05, 0x03]));
        Assert.IsType<UnknownReply>(TagReply.Parse([0x05, 0x00, 0x01]));
        Assert.IsType<UnknownReply>(TagReply.Parse([0x7F]));
    }

    [Fact]
    public void BuildsTheLastPartShortWithoutPadding()
    {
        byte[] payload = Payload(500);

        byte[] last = Packets.Part(2, payload, 240);

        Assert.Equal(4 + 20, last.Length);
        Assert.Equal([0x02, 0x00, 0x00, 0x00], last[..4]);
        Assert.Equal(payload[480..], last[4..]);
    }
}
