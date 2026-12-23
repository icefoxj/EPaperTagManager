using System.Diagnostics;
using EPaperTags.Core.Codec;

namespace EPaperTags.Core.Protocol;

/// <summary>Sends a payload to a tag: <see cref="ImageUploader"/> (PickSmart) or <see cref="XteUploader"/> (Poshiji).</summary>
public interface ITagUploader
{
    Task<UploadResult> UploadAsync(byte[] payload, IProgress<UploadProgress>? progress = null,
        CancellationToken cancellationToken = default);
}

/// <summary>Picks the uploader for a protocol.</summary>
public static class TagUploader
{
    /// <summary>
    /// The uploader for <paramref name="protocol"/>. <paramref name="slow"/> makes an XTE upload write smaller pieces,
    /// spaced out, as hass-ble-esl does after a failed attempt.
    /// </summary>
    public static ITagUploader Create(TagProtocol protocol, ITagTransport transport, Action<string>? log = null,
        bool slow = false) => protocol switch
    {
        TagProtocol.Xte => new XteUploader(transport, slow ? XteUploadOptions.Slow : null, log),
        _ => new ImageUploader(transport, null, log),
    };
}

/// <summary>XTE upload timing and limits, from hass-ble-esl (xte/const.py); docs/design.md §11.</summary>
public sealed class XteUploadOptions
{
    /// <summary>Pause after enabling the notifications: some adapters drop a write right after the CCCD write.</summary>
    public TimeSpan NotifySettle { get; init; } = TimeSpan.FromMilliseconds(500);

    /// <summary>How long to wait for the reply to each command.</summary>
    public TimeSpan ReplyTimeout { get; init; } = TimeSpan.FromSeconds(5);

    /// <summary>The longest write; the link's limit (MTU − 3) may lower it.</summary>
    public int MaxChunk { get; init; } = 244;

    /// <summary>A link that writes fewer bytes at a time is refused.</summary>
    public int MinChunk { get; init; } = 20;

    /// <summary>Pause between the writes of one frame.</summary>
    public TimeSpan ChunkGap { get; init; } = TimeSpan.Zero;

    /// <summary>Smaller writes, 30 ms apart: hass-ble-esl's settings for the attempt after a failure.</summary>
    public static XteUploadOptions Slow { get; } = new() { MaxChunk = 182, ChunkGap = TimeSpan.FromMilliseconds(30) };
}

/// <summary>
/// The Poshiji (XTE) sequence (docs/design.md §3.2): the start command with the object's length, answered
/// <c>01 ff bd</c>; the object's blocks, not answered; the end command, answered <c>04 ff</c> once the tag has the
/// picture. Every frame goes to the write characteristic in pieces of at most <see cref="XteUploadOptions.MaxChunk"/>
/// bytes.
/// </summary>
public sealed class XteUploader(ITagTransport transport, XteUploadOptions? options = null, Action<string>? log = null)
    : ITagUploader
{
    private readonly XteUploadOptions _options = options ?? new XteUploadOptions();

    public async Task<UploadResult> UploadAsync(byte[] payload, IProgress<UploadProgress>? progress = null,
        CancellationToken cancellationToken = default)
    {
        if (payload.Length == 0)
        {
            throw new ArgumentException("There is nothing to send.", nameof(payload));
        }

        var clock = Stopwatch.StartNew();
        var blocks = XtePackets.Blocks(payload);
        int chunk = Math.Min(_options.MaxChunk, transport.MaxWriteSize ?? _options.MaxChunk);
        if (chunk < _options.MinChunk)
        {
            throw new TagProtocolException(
                $"This link writes only {chunk} bytes at a time; an XTE tag needs at least {_options.MinChunk}.");
        }

        Log($"XTE object of {payload.Length} bytes in {blocks.Count} blocks, written {chunk} bytes at a time.");
        await Task.Delay(_options.NotifySettle, cancellationToken);

        await CommandAsync(XtePackets.Start(payload.Length), XtePackets.StartReply.ToArray(), "start", chunk, cancellationToken);

        // The blocks are not answered: the end command's reply says whether the tag has the picture.
        for (int i = 0; i < blocks.Count; i++)
        {
            byte[] block = blocks[i];
            Log($"→ block {i + 1}/{blocks.Count} ({block.Length} bytes): {Packets.ToHex(block.AsSpan(0, 9))} …");
            await WriteFrameAsync(block, chunk, cancellationToken);
            progress?.Report(new UploadProgress(i, blocks.Count, false));
        }

        await CommandAsync(XtePackets.End(), XtePackets.EndReply.ToArray(), "end", chunk, cancellationToken);
        return new UploadResult(blocks.Count, XtePackets.BlockDataSize, blocks.Count, 0, clock.Elapsed);
    }

    private async Task CommandAsync(byte[] frame, byte[] expected, string name, int chunk, CancellationToken cancellationToken)
    {
        transport.DiscardPendingNotifications();
        Log($"→ {Packets.ToHex(frame)}");
        await WriteFrameAsync(frame, chunk, cancellationToken);

        var deadline = Stopwatch.StartNew();
        while (true)
        {
            var left = _options.ReplyTimeout - deadline.Elapsed;
            byte[]? data = left > TimeSpan.Zero ? await transport.ReadNotificationAsync(left, cancellationToken) : null;
            if (data is null)
            {
                throw new TagProtocolException(name == "end"
                    ? $"The tag did not confirm the picture (no reply to the end command in {_options.ReplyTimeout.TotalSeconds:0.#} s). " +
                      "Some blocks may have been lost: try again."
                    : $"The tag did not answer the {name} command in {_options.ReplyTimeout.TotalSeconds:0.#} s. Check that it is " +
                      "close and that no other program is connected to it.");
            }

            Log($"← {Packets.ToHex(data)}");
            if (XtePackets.IsReply(data, expected))
            {
                return;
            }
        }
    }

    /// <summary>One frame as writes of at most <paramref name="chunk"/> bytes.</summary>
    private async Task WriteFrameAsync(byte[] frame, int chunk, CancellationToken cancellationToken)
    {
        for (int offset = 0; offset < frame.Length; offset += chunk)
        {
            if (offset > 0 && _options.ChunkGap > TimeSpan.Zero)
            {
                await Task.Delay(_options.ChunkGap, cancellationToken);
            }

            await transport.WriteCommandAsync(frame[offset..Math.Min(frame.Length, offset + chunk)], cancellationToken);
        }
    }

    private void Log(string message) => log?.Invoke(message);
}
