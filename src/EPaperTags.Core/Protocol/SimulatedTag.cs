using System.Buffers.Binary;
using System.Threading.Channels;

namespace EPaperTags.Core.Protocol;

/// <summary>How the simulated tag behaves.</summary>
public sealed class SimulatedTagOptions
{
    /// <summary>Message size announced in the reply to 01.</summary>
    public int MessageSize { get; init; } = 244;

    /// <summary>Ignores the first 01, as some real tags do.</summary>
    public bool DropFirstStart { get; init; }

    /// <summary>After receiving this part, asks for it again.</summary>
    public int? RepeatPart { get; init; }

    /// <summary>How many times it asks for <see cref="RepeatPart"/> again.</summary>
    public int RepeatCount { get; init; } = 1;

    /// <summary>Instead of asking for this part, answers <c>05 ErrorCode</c>.</summary>
    public int? ErrorAtPart { get; init; }

    public byte ErrorCode { get; init; } = 0x01;

    /// <summary>Answers 05 08 right after receiving this part (an early end).</summary>
    public int? DoneAfterPart { get; init; }

    /// <summary>Never answers.</summary>
    public bool Silent { get; init; }

    /// <summary>Bytes per write the "link" lets through.</summary>
    public int? MaxWriteSize { get; init; } = 512;
}

/// <summary>A packet written to the simulated tag.</summary>
public sealed record WrittenPacket(string Target, byte[] Data);

/// <summary>
/// A fake tag that answers like a real one, for the --simulate mode and the tests.
/// </summary>
public sealed class SimulatedTag(SimulatedTagOptions? options = null) : ITagTransport
{
    private readonly SimulatedTagOptions _options = options ?? new SimulatedTagOptions();
    private readonly Channel<byte[]> _notifications = Channel.CreateUnbounded<byte[]>();
    private readonly List<WrittenPacket> _written = [];
    private readonly List<int> _partLengths = [];
    private byte[]? _received;
    private bool _droppedStart;
    private int _repeatsDone;

    /// <summary>Everything written, in order.</summary>
    public IReadOnlyList<WrittenPacket> Written => _written;

    /// <summary>The image assembled from the parts received.</summary>
    public byte[]? Received => _received;

    /// <summary>Data bytes of each part received, in order.</summary>
    public IReadOnlyList<int> PartLengths => _partLengths;

    public int? MaxWriteSize => _options.MaxWriteSize;

    private int PartSize => _options.MessageSize - 4;

    public Task WriteCommandAsync(byte[] data, CancellationToken cancellationToken)
    {
        _written.Add(new WrittenPacket("FEF1", data.ToArray()));
        if (data.Length == 0)
        {
            return Task.CompletedTask;
        }

        switch (data[0])
        {
            case 0x01:
                if (_options.DropFirstStart && !_droppedStart)
                {
                    _droppedStart = true;
                    break;
                }

                Notify([0x01, (byte)(_options.MessageSize & 0xFF), (byte)(_options.MessageSize >> 8)]);
                break;

            case 0x02:
                if (data.Length < 5)
                {
                    Notify([0x02, 0x01]);
                    break;
                }

                int size = (int)BinaryPrimitives.ReadUInt32LittleEndian(data.AsSpan(1, 4));
                _received = new byte[size];
                Notify([0x02, 0x00]);
                break;

            case 0x03:
                RequestPart(0);
                break;
        }

        return Task.CompletedTask;
    }

    public Task WriteImageAsync(byte[] data, CancellationToken cancellationToken)
    {
        _written.Add(new WrittenPacket("FEF2", data.ToArray()));
        if (_received is null || data.Length < 4)
        {
            Notify([0x05, 0x01]);
            return Task.CompletedTask;
        }

        int index = (int)BinaryPrimitives.ReadUInt32LittleEndian(data);
        int length = data.Length - 4;
        int offset = index * PartSize;
        if (length > PartSize || offset + length > _received.Length)
        {
            Notify([0x05, 0x02]);
            return Task.CompletedTask;
        }

        Array.Copy(data, 4, _received, offset, length);
        _partLengths.Add(length);

        if (_options.DoneAfterPart == index)
        {
            Notify([0x05, 0x08]);
        }
        else if (_options.RepeatPart == index && _repeatsDone < _options.RepeatCount)
        {
            _repeatsDone++;
            RequestPart(index);
        }
        else if (_options.ErrorAtPart == index + 1)
        {
            Notify([0x05, _options.ErrorCode]);
        }
        else if ((index + 1) * PartSize >= _received.Length)
        {
            Notify([0x05, 0x08]);
        }
        else
        {
            RequestPart(index + 1);
        }

        return Task.CompletedTask;
    }

    public async Task<byte[]?> ReadNotificationAsync(TimeSpan timeout, CancellationToken cancellationToken)
    {
        using var timeoutSource = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        timeoutSource.CancelAfter(timeout);
        try
        {
            return await _notifications.Reader.ReadAsync(timeoutSource.Token);
        }
        catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested)
        {
            return null;
        }
    }

    public void DiscardPendingNotifications()
    {
        while (_notifications.Reader.TryRead(out _))
        {
        }
    }

    public ValueTask DisposeAsync() => ValueTask.CompletedTask;

    private void RequestPart(int part)
    {
        var message = new byte[6];
        message[0] = 0x05;
        BinaryPrimitives.WriteUInt32LittleEndian(message.AsSpan(2), (uint)part);
        Notify(message);
    }

    private void Notify(byte[] message)
    {
        if (!_options.Silent)
        {
            _notifications.Writer.TryWrite(message);
        }
    }
}
