using System.Buffers.Binary;
using System.Threading.Channels;
using EPaperTags.Core.Codec;

namespace EPaperTags.Core.Protocol;

/// <summary>How the simulated Poshiji tag behaves.</summary>
public sealed class SimulatedXteTagOptions
{
    /// <summary>Bytes per write the "link" lets through.</summary>
    public int? MaxWriteSize { get; init; } = 244;

    /// <summary>Loses this block (as through a congested Bluetooth proxy): the end command is then refused.</summary>
    public int? LoseBlock { get; init; }

    /// <summary>Sends a notification that is not an XTE reply before each reply (it must be ignored).</summary>
    public bool Noise { get; init; }

    /// <summary>Answers the start command with this body instead of <c>01 ff bd</c>.</summary>
    public byte[]? StartReplyBody { get; init; }

    /// <summary>Never answers.</summary>
    public bool Silent { get; init; }
}

/// <summary>
/// A fake Poshiji (XTE) tag for the --simulate mode and the tests (docs/design.md §3.2). It joins the writes into
/// frames, checks their lengths and checksums, collects the blocks and, at the end command, takes the object apart:
/// it answers <c>04 ff</c> only when the object is whole and valid.
/// </summary>
public sealed class SimulatedXteTag(SimulatedXteTagOptions? options = null) : ITagTransport
{
    private readonly SimulatedXteTagOptions _options = options ?? new SimulatedXteTagOptions();
    private readonly Channel<byte[]> _notifications = Channel.CreateUnbounded<byte[]>();
    private readonly List<WrittenPacket> _written = [];
    private readonly List<byte> _pending = [];
    private readonly List<byte[]> _frames = [];
    private byte[]? _object;
    private int _objectLength = -1;
    private int _nextBlock;
    private int _blockCount;
    private bool _blockMissing;

    /// <summary>Every write, in order.</summary>
    public IReadOnlyList<WrittenPacket> Written => _written;

    /// <summary>The frames rebuilt from the writes, in order.</summary>
    public IReadOnlyList<byte[]> Frames => _frames;

    /// <summary>The object, once the end command found it whole.</summary>
    public byte[]? Received { get; private set; }

    /// <summary>The picture the tag would show, once the end command found the object valid.</summary>
    public XteImage? Image { get; private set; }

    /// <summary>What the tag found wrong, when it refused the end command.</summary>
    public string? Problem { get; private set; }

    public int? MaxWriteSize => _options.MaxWriteSize;

    public Task WriteCommandAsync(byte[] data, CancellationToken cancellationToken)
    {
        _written.Add(new WrittenPacket("XTE", data.ToArray()));
        if (_options.MaxWriteSize is int max && data.Length > max)
        {
            throw new TagProtocolException($"The simulated link takes at most {max} bytes a write ({data.Length} written).");
        }

        _pending.AddRange(data);
        while (TryTakeFrame() is byte[] frame)
        {
            _frames.Add(frame);
            Handle(frame);
        }

        return Task.CompletedTask;
    }

    public Task WriteImageAsync(byte[] data, CancellationToken cancellationToken) =>
        throw new TagProtocolException("An XTE tag has no image characteristic.");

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

    /// <summary>A whole frame from the start of the bytes written so far, by the length its header gives.</summary>
    private byte[]? TryTakeFrame()
    {
        if (_pending.Count < 5)
        {
            return null;
        }

        if (_pending[0] != 'X' || _pending[1] != 'T' || _pending[2] != 'E')
        {
            throw new TagProtocolException("The simulated tag received bytes that do not start an XTE frame.");
        }

        int length = _pending[3] switch
        {
            0x01 => _pending[4],
            0x02 when _pending.Count >= 6 => _pending[4] << 8 | _pending[5],
            0x02 => int.MaxValue,
            _ => throw new TagProtocolException($"The simulated tag received an XTE frame of kind {_pending[3]:X2}."),
        };

        if (_pending.Count < length)
        {
            return null;
        }

        byte[] frame = [.. _pending.GetRange(0, length)];
        _pending.RemoveRange(0, length);
        return frame;
    }

    private void Handle(byte[] frame)
    {
        if (frame[3] == 0x01)
        {
            var payload = frame.AsSpan(6);
            if (frame[4] != frame.Length || XtePackets.Checksum(payload) != frame[5] || payload.Length == 0)
            {
                Reply([0xEE]);
                return;
            }

            if (payload[0] == XtePackets.CommandStart && payload.Length == 5)
            {
                _objectLength = (int)BinaryPrimitives.ReadUInt32BigEndian(payload[1..]);
                _object = new byte[_objectLength];
                _nextBlock = 0;
                _blockCount = XtePackets.BlockCount(_objectLength);
                _blockMissing = false;
                Reply(_options.StartReplyBody ?? XtePackets.StartReply.ToArray());
            }
            else if (payload[0] == XtePackets.CommandEnd)
            {
                End();
            }

            return;
        }

        // A block: XTE 02, length (uint16 BE), checksum, count, number, data.
        var block = frame.AsSpan(7);
        if (_object is null || block.Length < 2 || XtePackets.Checksum(block) != frame[6])
        {
            _blockMissing = true;
            return;
        }

        int count = block[0];
        int number = block[1];
        if (number == _options.LoseBlock)
        {
            _nextBlock = number + 1;
            _blockMissing = true;
            return;
        }

        int offset = number * XtePackets.BlockDataSize;
        var data = block[2..];
        if (count != _blockCount || number != _nextBlock || offset + data.Length > _object.Length
            || (number + 1 < count && data.Length != XtePackets.BlockDataSize))
        {
            _blockMissing = true;
            return;
        }

        data.CopyTo(_object.AsSpan(offset));
        _nextBlock = number + 1;
    }

    private void End()
    {
        if (_object is null)
        {
            Problem = "the end command came before a start command";
        }
        else if (_blockMissing || _nextBlock != _blockCount)
        {
            Problem = $"blocks missing ({_nextBlock} of {_blockCount} received in order)";
        }
        else
        {
            try
            {
                Image = XteEncoder.ParseObject(_object);
                Received = _object;
                Problem = null;
                Reply(XtePackets.EndReply.ToArray());
                return;
            }
            catch (InvalidDataException ex)
            {
                Problem = ex.Message;
            }
        }

        Reply([XtePackets.CommandEnd, 0x01]);
    }

    private void Reply(byte[] body)
    {
        if (_options.Silent)
        {
            return;
        }

        if (_options.Noise)
        {
            _notifications.Writer.TryWrite([0xFF, 0x01]);
        }

        _notifications.Writer.TryWrite(XtePackets.Reply(body));
    }
}
