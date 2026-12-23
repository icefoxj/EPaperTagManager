using System.Buffers.Binary;

namespace EPaperTags.Core.Protocol;

/// <summary>
/// The frames of the Poshiji (XTE) protocol (hass-ble-esl, xte/wire.py and const.py; docs/design.md §3.2). Commands
/// and blocks go to one write characteristic, without response; the replies come as notifications on another.
/// </summary>
public static class XtePackets
{
    /// <summary>The tag's service.</summary>
    public static readonly Guid ServiceUuid = new("00002760-08c2-11e1-9073-0e8ac72e1001");

    /// <summary>Commands and blocks are written here (write without response).</summary>
    public static readonly Guid WriteUuid = new("00002760-08c2-11e1-9073-0e8ac72e0001");

    /// <summary>The replies are notified here.</summary>
    public static readonly Guid NotifyUuid = new("00002760-08c2-11e1-9073-0e8ac72e0002");

    /// <summary>Data bytes per block: a 1220-byte block less its 9-byte header.</summary>
    public const int BlockDataSize = 1211;

    /// <summary>The longest command payload (the frame's length is one byte).</summary>
    public const int MaxCommandPayload = 249;

    public const byte CommandStart = 0x01;
    public const byte CommandEnd = 0x04;

    /// <summary>The body of the tag's reply to the start command.</summary>
    public static ReadOnlySpan<byte> StartReply => [0x01, 0xFF, 0xBD];

    /// <summary>The body of the tag's reply to the end command, once it has the picture.</summary>
    public static ReadOnlySpan<byte> EndReply => [0x04, 0xFF];

    private static ReadOnlySpan<byte> Prefix => "XTE"u8;

    /// <summary>A command frame: <c>XTE 01</c>, the frame length (one byte), the payload's checksum, the payload.</summary>
    public static byte[] Command(ReadOnlySpan<byte> payload)
    {
        if (payload.Length > MaxCommandPayload)
        {
            throw new ArgumentException($"An XTE command carries at most {MaxCommandPayload} bytes.", nameof(payload));
        }

        var frame = new byte[6 + payload.Length];
        Prefix.CopyTo(frame);
        frame[3] = 0x01;
        frame[4] = (byte)frame.Length;
        frame[5] = Checksum(payload);
        payload.CopyTo(frame.AsSpan(6));
        return frame;
    }

    /// <summary>The start command: <c>01</c> + the object's length (uint32 BE).</summary>
    public static byte[] Start(int objectLength)
    {
        Span<byte> payload = stackalloc byte[5];
        payload[0] = CommandStart;
        BinaryPrimitives.WriteUInt32BigEndian(payload[1..], checked((uint)objectLength));
        return Command(payload);
    }

    /// <summary>The end command: <c>04 00</c>.</summary>
    public static byte[] End() => Command([CommandEnd, 0x00]);

    /// <summary>Blocks needed for an object of this length.</summary>
    public static int BlockCount(int objectLength) => (objectLength + BlockDataSize - 1) / BlockDataSize;

    /// <summary>
    /// The object in numbered blocks: <c>XTE 02</c>, the frame length (uint16 BE), the payload's checksum, then the
    /// payload: the block count, the block number and up to 1211 bytes of the object.
    /// </summary>
    public static IReadOnlyList<byte[]> Blocks(byte[] obj)
    {
        int count = BlockCount(obj.Length);
        if (count is < 1 or > 255)
        {
            throw new ArgumentException(
                $"An XTE object of {obj.Length} bytes needs {count} blocks; the protocol allows 1 to 255.", nameof(obj));
        }

        var blocks = new byte[count][];
        for (int number = 0; number < count; number++)
        {
            int offset = number * BlockDataSize;
            int length = Math.Min(BlockDataSize, obj.Length - offset);
            var payload = new byte[2 + length];
            payload[0] = (byte)count;
            payload[1] = (byte)number;
            Array.Copy(obj, offset, payload, 2, length);

            var frame = new byte[7 + payload.Length];
            Prefix.CopyTo(frame);
            frame[3] = 0x02;
            BinaryPrimitives.WriteUInt16BigEndian(frame.AsSpan(4), (ushort)frame.Length);
            frame[6] = Checksum(payload);
            payload.CopyTo(frame, 7);
            blocks[number] = frame;
        }

        return blocks;
    }

    /// <summary>The low byte of the sum of the bytes.</summary>
    public static byte Checksum(ReadOnlySpan<byte> data)
    {
        int sum = 0;
        foreach (byte b in data)
        {
            sum += b;
        }

        return (byte)sum;
    }

    /// <summary>
    /// The body of an <c>XTE 04</c> reply, or null when the notification is not one (hass-ble-esl ignores those).
    /// A malformed reply throws.
    /// </summary>
    public static byte[]? ReplyBody(ReadOnlySpan<byte> frame)
    {
        if (frame.Length < 4 || !frame[..3].SequenceEqual(Prefix) || frame[3] != 0x04)
        {
            return null;
        }

        if (frame.Length < 6)
        {
            throw new TagProtocolException("The tag sent a truncated XTE reply.");
        }

        int length = frame[4];
        if (length < 7 || length > frame.Length)
        {
            throw new TagProtocolException($"The tag sent an XTE reply with a bad length ({length} of {frame.Length} bytes).");
        }

        var body = frame[6..length];
        if (Checksum(body) != frame[5])
        {
            throw new TagProtocolException("The tag sent an XTE reply with a bad checksum.");
        }

        return body.ToArray();
    }

    /// <summary>
    /// True when the notification is the <c>XTE 04</c> reply with <paramref name="expected"/> as its body; false when
    /// it is not an XTE reply. Any other reply throws: only the known positive replies count.
    /// </summary>
    public static bool IsReply(ReadOnlySpan<byte> frame, ReadOnlySpan<byte> expected)
    {
        byte[]? body = ReplyBody(frame);
        if (body is null)
        {
            return false;
        }

        return body.AsSpan().SequenceEqual(expected)
            ? true
            : throw new TagProtocolException($"The tag answered {Packets.ToHex(body)} (expected {Packets.ToHex(expected)}).");
    }

    /// <summary>A reply frame as the tag sends it, for the simulated tag and the tests.</summary>
    public static byte[] Reply(ReadOnlySpan<byte> body)
    {
        var frame = new byte[6 + body.Length];
        Prefix.CopyTo(frame);
        frame[3] = 0x04;
        frame[4] = (byte)frame.Length;
        frame[5] = Checksum(body);
        body.CopyTo(frame.AsSpan(6));
        return frame;
    }
}
