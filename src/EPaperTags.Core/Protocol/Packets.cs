using System.Buffers.Binary;
using System.Text;

namespace EPaperTags.Core.Protocol;

/// <summary>An error in the conversation with the tag (unexpected reply, error code or no reply).</summary>
public sealed class TagProtocolException(string message) : Exception(message);

/// <summary>Builds the packets sent to the tag.</summary>
public static class Packets
{
    /// <summary>Command 01: asks for the size of each image message.</summary>
    public static byte[] Start() => [0x01];

    /// <summary>
    /// Command 02: announces the total image size, in 8 bytes as atc1441 and hass-ble-esl do: <c>02</c> + uint32 LE
    /// + <c>00 00 00</c>. (In hass-ble-esl a 6th byte of 01 would mean real QuickLZ, which is not used.)
    /// </summary>
    public static byte[] Size(int payloadBytes)
    {
        var packet = new byte[8];
        packet[0] = 0x02;
        BinaryPrimitives.WriteUInt32LittleEndian(packet.AsSpan(1, 4), checked((uint)payloadBytes));
        return packet;
    }

    /// <summary>Command 03: starts the transfer; the tag then asks for the parts.</summary>
    public static byte[] ImageStart() => [0x03];

    public static int PartCount(int payloadBytes, int partSize) => (payloadBytes + partSize - 1) / partSize;

    /// <summary>
    /// A part for FEF2: the part index (uint32 LE) + up to <paramref name="partSize"/> bytes. The last part is
    /// shorter, without padding.
    /// </summary>
    public static byte[] Part(int index, byte[] payload, int partSize)
    {
        int offset = index * partSize;
        if (index < 0 || offset >= payload.Length)
        {
            throw new ArgumentOutOfRangeException(nameof(index), $"Part {index} does not exist.");
        }

        int length = Math.Min(partSize, payload.Length - offset);
        var packet = new byte[4 + length];
        BinaryPrimitives.WriteUInt32LittleEndian(packet, (uint)index);
        Array.Copy(payload, offset, packet, 4, length);
        return packet;
    }

    /// <summary>Bytes as hexadecimal separated by spaces, for the verbose log.</summary>
    public static string ToHex(ReadOnlySpan<byte> data)
    {
        var text = new StringBuilder(data.Length * 3);
        foreach (byte b in data)
        {
            if (text.Length > 0)
            {
                text.Append(' ');
            }

            text.Append(b.ToString("X2"));
        }

        return text.ToString();
    }
}

/// <summary>A FEF1 notification, parsed.</summary>
public abstract record TagReply
{
    public static TagReply Parse(byte[] data) => data switch
    {
        [0x01, var low, var high, ..] => new StartReply(low | high << 8),
        [0x02, var status, ..] => new SizeReply(status),
        [0x05, 0x00, var b0, var b1, var b2, var b3, ..] => new PartRequest(b0 | b1 << 8 | b2 << 16 | b3 << 24),
        [0x05, 0x00, ..] => new UnknownReply(data),
        [0x05, 0x08, ..] => new TransferDone(),
        [0x05, var code, ..] => new TransferError(code),
        _ => new UnknownReply(data),
    };
}

/// <summary><c>01 LL HH</c>: the size of each image message (normally 244).</summary>
public sealed record StartReply(int MessageSize) : TagReply;

/// <summary><c>02 SS</c>: reply to the size; SS = 00 means accepted.</summary>
public sealed record SizeReply(byte Status) : TagReply;

/// <summary><c>05 00</c> + uint32 LE: the tag asks for this part.</summary>
public sealed record PartRequest(int Part) : TagReply;

/// <summary><c>05 08</c>: the tag has the whole image and will refresh its screen.</summary>
public sealed record TransferDone : TagReply;

/// <summary><c>05 xx</c> with xx other than 00 and 08: an error.</summary>
public sealed record TransferError(byte Code) : TagReply;

/// <summary>Anything else.</summary>
public sealed record UnknownReply(byte[] Raw) : TagReply
{
    public override string ToString() => $"unknown reply {Packets.ToHex(Raw)}";
}
