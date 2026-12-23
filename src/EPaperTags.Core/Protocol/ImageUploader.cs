using System.Diagnostics;

namespace EPaperTags.Core.Protocol;

/// <summary>Upload timing and limits. The defaults come from hass-ble-esl (const.py); docs/design.md §11.</summary>
public sealed class UploadOptions
{
    /// <summary>Pause after enabling the notifications and before the first 01.</summary>
    public TimeSpan NotifySettle { get; init; } = TimeSpan.FromMilliseconds(200);

    /// <summary>How long to wait for the reply to each 01 attempt.</summary>
    public TimeSpan StartProbeTimeout { get; init; } = TimeSpan.FromMilliseconds(400);

    /// <summary>How many times to try 01 (the tag may ignore the first one).</summary>
    public int StartProbeAttempts { get; init; } = 3;

    /// <summary>How long to wait for any other reply.</summary>
    public TimeSpan ReplyTimeout { get; init; } = TimeSpan.FromSeconds(10);

    /// <summary>Give up when the tag asks for the same part this many times in a row.</summary>
    public int MaxSamePartRequests { get; init; } = 6;

    /// <summary>
    /// Pause before each resend: at the n-th request in a row for the same part, wait ResendBackoff × (n − 1), as
    /// hass-ble-esl does.
    /// </summary>
    public TimeSpan ResendBackoff { get; init; } = TimeSpan.FromMilliseconds(50);

    /// <summary>The part size every source observed; another value logs a warning.</summary>
    public int ExpectedPartSize { get; init; } = 240;
}

/// <summary>A part just sent.</summary>
public sealed record UploadProgress(int Part, int PartCount, bool IsResend);

/// <summary>Summary of a successful upload.</summary>
public sealed record UploadResult(int PartCount, int PartSize, int Sends, int Resends, TimeSpan Elapsed);

/// <summary>The whole sequence: 01 → 02 → 03 → the parts the tag asks for → 05 08 (docs/design.md §3).</summary>
public sealed class ImageUploader(ITagTransport transport, UploadOptions? options = null, Action<string>? log = null)
    : ITagUploader
{
    private readonly UploadOptions _options = options ?? new UploadOptions();

    public async Task<UploadResult> UploadAsync(
        byte[] payload,
        IProgress<UploadProgress>? progress = null,
        CancellationToken cancellationToken = default)
    {
        if (payload.Length == 0)
        {
            throw new ArgumentException("There is nothing to send.", nameof(payload));
        }

        var clock = Stopwatch.StartNew();

        // Give the tag time after enabling the notifications (hass-ble-esl: NOTIFY_SETTLE_S).
        await Task.Delay(_options.NotifySettle, cancellationToken);

        int messageSize = await StartAsync(cancellationToken);
        int partSize = messageSize - 4;
        if (partSize <= 0)
        {
            throw new TagProtocolException($"The tag announced {messageSize}-byte messages, which makes no sense.");
        }

        if (partSize != _options.ExpectedPartSize)
        {
            Log($"Warning: the tag asked for {partSize}-byte parts (the sources say {_options.ExpectedPartSize}).");
        }

        if (transport.MaxWriteSize is int maxWrite && maxWrite < messageSize)
        {
            throw new TagProtocolException(
                $"This link writes only {maxWrite} bytes at a time (MTU {maxWrite + 3}), but each part is " +
                $"{messageSize} bytes. An MTU of at least {messageSize + 3} is needed.");
        }

        await SendCommandAsync(Packets.Size(payload.Length), cancellationToken);
        var sizeReply = await ExpectReplyAsync(cancellationToken, ignoreLateStartReplies: true);
        if (sizeReply is not SizeReply { Status: 0 })
        {
            throw new TagProtocolException($"The tag refused the size of {payload.Length} bytes ({sizeReply}).");
        }

        await SendCommandAsync(Packets.ImageStart(), cancellationToken);
        var firstRequest = await ExpectReplyAsync(cancellationToken);
        if (firstRequest is not PartRequest request)
        {
            throw new TagProtocolException($"Unexpected reply to command 03 ({firstRequest}).");
        }

        return await SendPartsAsync(payload, partSize, request.Part, progress, clock, cancellationToken);
    }

    /// <summary>
    /// Sends 01 up to <see cref="UploadOptions.StartProbeAttempts"/> times, because the tag may ignore the first one
    /// right after the notifications are enabled (hass-ble-esl).
    /// </summary>
    private async Task<int> StartAsync(CancellationToken cancellationToken)
    {
        for (int attempt = 1; attempt <= _options.StartProbeAttempts; attempt++)
        {
            transport.DiscardPendingNotifications();
            await SendCommandAsync(Packets.Start(), cancellationToken);

            byte[]? data = await transport.ReadNotificationAsync(_options.StartProbeTimeout, cancellationToken);
            if (data is null)
            {
                Log($"No reply to 01 (attempt {attempt} of {_options.StartProbeAttempts}).");
                continue;
            }

            Log($"← FEF1 {Packets.ToHex(data)}");
            return TagReply.Parse(data) is StartReply start
                ? start.MessageSize
                : throw new TagProtocolException($"Unexpected reply to command 01: {Packets.ToHex(data)}.");
        }

        throw new TagProtocolException(
            $"The tag did not answer command 01 after {_options.StartProbeAttempts} attempts. " +
            "Check that it is close and that no other program (nRF Connect, a browser) is connected to it.");
    }

    private async Task<UploadResult> SendPartsAsync(
        byte[] payload,
        int partSize,
        int firstPart,
        IProgress<UploadProgress>? progress,
        Stopwatch clock,
        CancellationToken cancellationToken)
    {
        int total = Packets.PartCount(payload.Length, partSize);
        int part = firstPart;
        int lastRequested = firstPart;
        int sameCount = 1;
        int sends = 0;
        int resends = 0;

        while (true)
        {
            if (part < 0 || part >= total)
            {
                throw new TagProtocolException($"The tag asked for part {part}, but there are only {total} (0 to {total - 1}).");
            }

            byte[] packet = Packets.Part(part, payload, partSize);
            Log($"→ FEF2 {Packets.ToHex(packet)}");
            await transport.WriteImageAsync(packet, cancellationToken);
            sends++;
            progress?.Report(new UploadProgress(part, total, sameCount > 1));

            var reply = await ExpectReplyAsync(cancellationToken);
            switch (reply)
            {
                case TransferDone:
                    // A "done" before the last part is an incomplete transfer.
                    if (part + 1 < total)
                    {
                        throw new TagProtocolException(
                            $"The tag answered 05 08 after part {part}, but {total - part - 1} parts were still missing.");
                    }

                    return new UploadResult(total, partSize, sends, resends, clock.Elapsed);

                case PartRequest next when next.Part == lastRequested:
                    sameCount++;
                    resends++;
                    if (sameCount >= _options.MaxSamePartRequests)
                    {
                        throw new TagProtocolException(
                            $"The transfer stalled: the tag asked for part {next.Part} {sameCount} times in a row.");
                    }

                    Log($"The tag asked for part {next.Part} again; resend no. {sameCount - 1}.");
                    // A tag still storing the previous part tends to refuse an immediate resend (hass-ble-esl).
                    await Task.Delay(_options.ResendBackoff * (sameCount - 1), cancellationToken);
                    part = next.Part;
                    break;

                case PartRequest next:
                    sameCount = 1;
                    lastRequested = next.Part;
                    part = next.Part;
                    break;

                case TransferError error:
                    throw new TagProtocolException($"The tag returned error 05 {error.Code:X2} after part {part}.");

                default:
                    throw new TagProtocolException($"Unexpected reply after part {part} ({reply}).");
            }
        }
    }

    private async Task SendCommandAsync(byte[] packet, CancellationToken cancellationToken)
    {
        Log($"→ FEF1 {Packets.ToHex(packet)}");
        await transport.WriteCommandAsync(packet, cancellationToken);
    }

    private async Task<TagReply> ExpectReplyAsync(CancellationToken cancellationToken, bool ignoreLateStartReplies = false)
    {
        while (true)
        {
            byte[] data = await transport.ReadNotificationAsync(_options.ReplyTimeout, cancellationToken)
                ?? throw new TagProtocolException(
                    $"The tag stopped answering (waited {_options.ReplyTimeout.TotalSeconds:0.#} s).");

            Log($"← FEF1 {Packets.ToHex(data)}");
            var reply = TagReply.Parse(data);

            // When a repeated 01 got a late reply, that reply arrives now: ignore it.
            if (ignoreLateStartReplies && reply is StartReply)
            {
                Log("Late reply to a repeated 01; ignored.");
                continue;
            }

            return reply;
        }
    }

    private void Log(string message) => log?.Invoke(message);
}
