using System.Threading.Channels;
using Etiquetas.Core.Advertising;
using Etiquetas.Core.Protocol;
using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.GenericAttributeProfile;
using Windows.Storage.Streams;

namespace Etiquetas.Cli.Bluetooth;

/// <summary>
/// Ligação real a uma etiqueta, com as APIs WinRT de Bluetooth. Não emparelha: liga-se
/// diretamente pelo endereço.
/// </summary>
public sealed class WinRtTagTransport : ITagTransport
{
    private readonly BluetoothLEDevice _device;
    private readonly GattSession _session;
    private readonly GattDeviceService _service;
    private readonly GattCharacteristic _command;
    private readonly GattCharacteristic _image;
    private readonly Channel<byte[]> _notifications = Channel.CreateUnbounded<byte[]>();

    private WinRtTagTransport(
        BluetoothLEDevice device,
        GattSession session,
        GattDeviceService service,
        GattCharacteristic command,
        GattCharacteristic image)
    {
        _device = device;
        _session = session;
        _service = service;
        _command = command;
        _image = image;

        // O handler tem de estar registado antes de ativar as notificações.
        _command.ValueChanged += OnValueChanged;
    }

    /// <summary>MTU − 3 (o cabeçalho ATT de uma escrita).</summary>
    public int? MaxWriteSize => _session.MaxPduSize - 3;

    /// <summary>
    /// Liga à etiqueta. Atenção: o Windows só encontra um aparelho não emparelhado se ele
    /// tiver aparecido numa procura recente (FromBluetoothAddressAsync devolve null).
    /// </summary>
    public static async Task<WinRtTagTransport> ConnectAsync(ulong address, Action<string>? log, CancellationToken cancellationToken)
    {
        var device = await BluetoothLEDevice.FromBluetoothAddressAsync(address).AsTask(cancellationToken)
            ?? throw new TagProtocolException(
                $"O Windows não encontrou a etiqueta {TagAddress.Format(address)}. Ela tem de aparecer numa procura Bluetooth antes da ligação.");

        GattSession? session = null;
        GattDeviceService? service = null;
        WinRtTagTransport transport;
        try
        {
            // Manter a ligação aberta durante todo o envio.
            session = await GattSession.FromDeviceIdAsync(device.BluetoothDeviceId).AsTask(cancellationToken);
            session.MaintainConnection = true;

            (service, ushort serviceId) = await FindServiceAsync(device, log, cancellationToken);

            var result = await service.GetCharacteristicsAsync(BluetoothCacheMode.Uncached).AsTask(cancellationToken);
            if (result.Status != GattCommunicationStatus.Success)
            {
                throw new TagProtocolException($"Não consegui ler as características da etiqueta ({result.Status}).");
            }

            // Com o serviço FEF0, os comandos estão na FEF1 e a imagem na FEF2.
            var command = FindCharacteristic(result.Characteristics, (ushort)(serviceId + 1));
            var image = FindCharacteristic(result.Characteristics, (ushort)(serviceId + 2));
            log?.Invoke($"Serviço 0x{serviceId:X4}; comandos 0x{serviceId + 1:X4} ({command.CharacteristicProperties}); " +
                        $"imagem 0x{serviceId + 2:X4} ({image.CharacteristicProperties}); MTU {session.MaxPduSize}.");

            transport = new WinRtTagTransport(device, session, service, command, image);
        }
        catch
        {
            service?.Dispose();
            session?.Dispose();
            device.Dispose();
            throw;
        }

        try
        {
            await transport.EnableNotificationsAsync(cancellationToken);
            return transport;
        }
        catch
        {
            await transport.DisposeAsync();
            throw;
        }
    }

    public Task WriteCommandAsync(byte[] data, CancellationToken cancellationToken) =>
        WriteAsync(_command, data, cancellationToken);

    public Task WriteImageAsync(byte[] data, CancellationToken cancellationToken) =>
        WriteAsync(_image, data, cancellationToken);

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

    /// <summary>
    /// Fecha a ligação. Não se escreve no CCCD para desligar as notificações: depois do
    /// 05 08 a etiqueta pode já ter desligado, e essa escrita ficaria à espera ~7 s.
    /// Libertar todos os objetos chega para o Windows desligar.
    /// </summary>
    public ValueTask DisposeAsync()
    {
        _command.ValueChanged -= OnValueChanged;
        _notifications.Writer.TryComplete();
        _session.MaintainConnection = false;
        _service.Dispose();
        _session.Dispose();
        _device.Dispose();
        return ValueTask.CompletedTask;
    }

    /// <summary>
    /// Espera até o Windows fechar a ligação à etiqueta. As fontes desligam logo depois do
    /// 05 08 e algumas etiquetas só atualizam o ecrã quando a ligação fecha. No Windows não
    /// há um "desligar": a ligação fecha quando nenhum programa tem objetos dessa etiqueta.
    /// Devolve falso se ao fim de cerca de 18 s a ligação ainda estiver aberta.
    /// </summary>
    public static async Task<bool> WaitForDisconnectAsync(ulong address, CancellationToken cancellationToken)
    {
        // Os objetos WinRT só largam a etiqueta quando o .NET os liberta.
        GC.Collect();
        GC.WaitForPendingFinalizers();
        GC.Collect();

        // Cada leitura do estado cria, por instantes, uma referência à etiqueta, e o Windows
        // só fecha a ligação quando passa algum tempo sem referências. Por isso lê-se poucas
        // vezes, com pausas cada vez maiores (ler de meio em meio segundo impedia o fecho).
        foreach (int seconds in new[] { 4, 6, 8 })
        {
            await Task.Delay(TimeSpan.FromSeconds(seconds), cancellationToken);
            if (!await IsConnectedAsync(address, cancellationToken))
            {
                return true;
            }
        }

        return false;
    }

    /// <summary>
    /// Diz se o Windows tem neste momento uma ligação aberta à etiqueta (deste ou de outro
    /// programa). Criar um BluetoothLEDevice não abre ligação; serve só para ler o estado.
    /// </summary>
    public static async Task<bool> IsConnectedAsync(ulong address, CancellationToken cancellationToken)
    {
        using var device = await BluetoothLEDevice.FromBluetoothAddressAsync(address).AsTask(cancellationToken);
        return device is not null && device.ConnectionStatus == BluetoothConnectionStatus.Connected;
    }

    private static async Task<(GattDeviceService Service, ushort ShortId)> FindServiceAsync(
        BluetoothLEDevice device,
        Action<string>? log,
        CancellationToken cancellationToken)
    {
        const int attempts = 3;
        GattCommunicationStatus lastStatus = GattCommunicationStatus.Unreachable;

        for (int attempt = 1; attempt <= attempts; attempt++)
        {
            foreach (ushort shortId in TagAdvertisement.ServiceShortIds)
            {
                // Uma procura de serviços sem cache também abre a ligação.
                var result = await device
                    .GetGattServicesForUuidAsync(BluetoothUuidHelper.FromShortId(shortId), BluetoothCacheMode.Uncached)
                    .AsTask(cancellationToken);
                lastStatus = result.Status;

                if (result.Status == GattCommunicationStatus.Success && result.Services.Count > 0)
                {
                    // Liberta os serviços repetidos, se houver mais do que um.
                    foreach (var extra in result.Services.Skip(1))
                    {
                        extra.Dispose();
                    }

                    return (result.Services[0], shortId);
                }

                if (result.Status != GattCommunicationStatus.Success)
                {
                    break; // a ligação falhou: não vale a pena tentar os outros serviços agora
                }
            }

            log?.Invoke($"Ligação ainda não pronta ({lastStatus}); tentativa {attempt} de {attempts}.");
            await Task.Delay(TimeSpan.FromSeconds(1), cancellationToken);
        }

        throw new TagProtocolException(lastStatus == GattCommunicationStatus.Success
            ? "A etiqueta não tem o serviço FEF0 (nem FDF0 ou FCF0)."
            : $"Não consegui ligar à etiqueta ({lastStatus}). Aproxime-a do PC e confirme que nenhum outro programa está ligado a ela.");
    }

    private static GattCharacteristic FindCharacteristic(IReadOnlyList<GattCharacteristic> characteristics, ushort shortId)
    {
        var uuid = BluetoothUuidHelper.FromShortId(shortId);
        return characteristics.FirstOrDefault(c => c.Uuid == uuid)
            ?? throw new TagProtocolException($"A etiqueta não tem a característica 0x{shortId:X4}.");
    }

    private async Task EnableNotificationsAsync(CancellationToken cancellationToken)
    {
        if (!_command.CharacteristicProperties.HasFlag(GattCharacteristicProperties.Notify))
        {
            throw new TagProtocolException("A característica de comandos não permite notificações.");
        }

        var result = await _command
            .WriteClientCharacteristicConfigurationDescriptorWithResultAsync(GattClientCharacteristicConfigurationDescriptorValue.Notify)
            .AsTask(cancellationToken);
        if (result.Status != GattCommunicationStatus.Success)
        {
            throw new TagProtocolException($"Não consegui ativar as notificações ({Describe(result)}).");
        }
    }

    /// <summary>Escreve com resposta quando a característica o permite; senão, sem resposta.</summary>
    private static async Task WriteAsync(GattCharacteristic characteristic, byte[] data, CancellationToken cancellationToken)
    {
        var option = characteristic.CharacteristicProperties.HasFlag(GattCharacteristicProperties.Write)
            ? GattWriteOption.WriteWithResponse
            : GattWriteOption.WriteWithoutResponse;

        var result = await characteristic.WriteValueWithResultAsync(WinRtBuffers.ToBuffer(data), option).AsTask(cancellationToken);
        if (result.Status != GattCommunicationStatus.Success)
        {
            throw new TagProtocolException($"A escrita na característica falhou ({Describe(result)}).");
        }
    }

    private static string Describe(GattWriteResult result) =>
        result.ProtocolError is byte error ? $"{result.Status}, erro ATT 0x{error:X2}" : result.Status.ToString();

    private void OnValueChanged(GattCharacteristic sender, GattValueChangedEventArgs args) =>
        _notifications.Writer.TryWrite(WinRtBuffers.ToBytes(args.CharacteristicValue));
}

/// <summary>Conversões entre byte[] e IBuffer com DataReader e DataWriter.</summary>
internal static class WinRtBuffers
{
    public static byte[] ToBytes(IBuffer buffer)
    {
        var bytes = new byte[buffer.Length];
        using var reader = DataReader.FromBuffer(buffer);
        reader.ReadBytes(bytes);
        return bytes;
    }

    public static IBuffer ToBuffer(byte[] data)
    {
        using var writer = new DataWriter();
        writer.WriteBytes(data);
        return writer.DetachBuffer();
    }
}
