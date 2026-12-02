using System.Buffers.Binary;
using System.Text;

namespace Etiquetas.Core.Protocol;

/// <summary>Erro na conversa com a etiqueta (resposta inesperada, erro ou falta de resposta).</summary>
public sealed class TagProtocolException(string message) : Exception(message);

/// <summary>Monta os pacotes que se enviam à etiqueta.</summary>
public static class Packets
{
    /// <summary>Comando 01: pede o tamanho de cada mensagem de imagem.</summary>
    public static byte[] Start() => [0x01];

    /// <summary>
    /// Comando 02: anuncia o tamanho total da imagem, em 8 bytes como o atc1441 e o
    /// hass-ble-esl: <c>02</c> + uint32 LE + <c>00 00 00</c>. (No hass, um 6.º byte a 01
    /// indicaria QuickLZ verdadeiro, que não usamos.)
    /// </summary>
    public static byte[] Size(int payloadBytes)
    {
        var packet = new byte[8];
        packet[0] = 0x02;
        BinaryPrimitives.WriteUInt32LittleEndian(packet.AsSpan(1, 4), checked((uint)payloadBytes));
        return packet;
    }

    /// <summary>Comando 03: começa a transferência; a etiqueta passa a pedir as partes.</summary>
    public static byte[] ImageStart() => [0x03];

    public static int PartCount(int payloadBytes, int partSize) => (payloadBytes + partSize - 1) / partSize;

    /// <summary>
    /// Uma parte para a FEF2: número da parte (uint32 LE) + até <paramref name="partSize"/>
    /// bytes. A última parte vai mais curta, sem enchimento.
    /// </summary>
    public static byte[] Part(int index, byte[] payload, int partSize)
    {
        int offset = index * partSize;
        if (index < 0 || offset >= payload.Length)
        {
            throw new ArgumentOutOfRangeException(nameof(index), $"A parte {index} não existe.");
        }

        int length = Math.Min(partSize, payload.Length - offset);
        var packet = new byte[4 + length];
        BinaryPrimitives.WriteUInt32LittleEndian(packet, (uint)index);
        Array.Copy(payload, offset, packet, 4, length);
        return packet;
    }

    /// <summary>Bytes em hexadecimal separados por espaços, para o modo --verbose.</summary>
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

/// <summary>Uma notificação da FEF1, já interpretada.</summary>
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

/// <summary><c>01 LL HH</c>: tamanho de cada mensagem de imagem (normalmente 244).</summary>
public sealed record StartReply(int MessageSize) : TagReply;

/// <summary><c>02 SS</c>: resposta ao tamanho; SS = 00 quer dizer que aceitou.</summary>
public sealed record SizeReply(byte Status) : TagReply;

/// <summary><c>05 00</c> + uint32 LE: a etiqueta pede esta parte.</summary>
public sealed record PartRequest(int Part) : TagReply;

/// <summary><c>05 08</c>: a etiqueta tem a imagem toda e vai atualizar o ecrã.</summary>
public sealed record TransferDone : TagReply;

/// <summary><c>05 xx</c> com xx diferente de 00 e de 08: erro.</summary>
public sealed record TransferError(byte Code) : TagReply;

/// <summary>Qualquer outra coisa.</summary>
public sealed record UnknownReply(byte[] Raw) : TagReply
{
    public override string ToString() => $"resposta desconhecida {Packets.ToHex(Raw)}";
}
