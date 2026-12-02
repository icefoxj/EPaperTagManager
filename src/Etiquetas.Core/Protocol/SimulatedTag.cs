using System.Buffers.Binary;
using System.Threading.Channels;

namespace Etiquetas.Core.Protocol;

/// <summary>Como a etiqueta simulada se deve portar.</summary>
public sealed class SimulatedTagOptions
{
    /// <summary>Tamanho de mensagem anunciado na resposta ao 01.</summary>
    public int MessageSize { get; init; } = 244;

    /// <summary>Ignora o primeiro 01, como algumas etiquetas reais.</summary>
    public bool DropFirstStart { get; init; }

    /// <summary>Depois de receber esta parte, pede-a outra vez.</summary>
    public int? RepeatPart { get; init; }

    /// <summary>Quantas vezes volta a pedir <see cref="RepeatPart"/>.</summary>
    public int RepeatCount { get; init; } = 1;

    /// <summary>Em vez de pedir esta parte, responde <c>05 ErrorCode</c>.</summary>
    public int? ErrorAtPart { get; init; }

    public byte ErrorCode { get; init; } = 0x01;

    /// <summary>Responde 05 08 logo depois de receber esta parte (fim antes do tempo).</summary>
    public int? DoneAfterPart { get; init; }

    /// <summary>Nunca responde.</summary>
    public bool Silent { get; init; }

    /// <summary>Bytes por escrita que a "ligação" deixa passar.</summary>
    public int? MaxWriteSize { get; init; } = 512;
}

/// <summary>Um pacote escrito na etiqueta simulada.</summary>
public sealed record WrittenPacket(string Target, byte[] Data);

/// <summary>
/// Uma etiqueta falsa que responde como a real. Serve para o modo --simular e para os testes.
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

    /// <summary>Tudo o que foi escrito, pela ordem.</summary>
    public IReadOnlyList<WrittenPacket> Written => _written;

    /// <summary>A imagem montada a partir das partes recebidas.</summary>
    public byte[]? Received => _received;

    /// <summary>Bytes de dados de cada parte recebida, pela ordem.</summary>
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
