using System.Threading.Channels;
using EPaperTags.Core.Advertising;
using EPaperTags.Core.Protocol;
using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.GenericAttributeProfile;
using Windows.Storage.Streams;

namespace EPaperTags.Windows.Bluetooth;

/// <summary>A real link to a tag through the WinRT Bluetooth APIs. No pairing: it connects by address.</summary>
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

        // The handler must be registered before the notifications are enabled.
        _command.ValueChanged += OnValueChanged;
    }

    /// <summary>MTU − 3 (the ATT header of a write).</summary>
    public int? MaxWriteSize => _session.MaxPduSize - 3;

    /// <summary>
    /// Connects to the tag. Windows finds an unpaired device only when it showed up in a recent scan
    /// (FromBluetoothAddressAsync returns null otherwise).
    /// </summary>
    public static async Task<WinRtTagTransport> ConnectAsync(ulong address, Action<string>? log, CancellationToken cancellationToken)
    {
        var device = await BluetoothLEDevice.FromBluetoothAddressAsync(address).AsTask(cancellationToken)
            ?? throw new TagProtocolException(
                $"Windows did not find the tag {TagAddress.Format(address)}. It must show up in a Bluetooth scan before connecting.");

        GattSession? session = null;
        GattDeviceService? service = null;
        WinRtTagTransport transport;
        try
        {
            // Keep the link open for the whole upload.
            session = await GattSession.FromDeviceIdAsync(device.BluetoothDeviceId).AsTask(cancellationToken);
            session.MaintainConnection = true;

            (service, ushort serviceId) = await FindServiceAsync(device, log, cancellationToken);

            var result = await service.GetCharacteristicsAsync(BluetoothCacheMode.Uncached).AsTask(cancellationToken);
            if (result.Status != GattCommunicationStatus.Success)
            {
                throw new TagProtocolException($"Could not read the tag's characteristics ({result.Status}).");
            }

            // With service FEF0 the commands are on FEF1 and the image on FEF2.
            var command = FindCharacteristic(result.Characteristics, (ushort)(serviceId + 1));
            var image = FindCharacteristic(result.Characteristics, (ushort)(serviceId + 2));
            log?.Invoke($"Service 0x{serviceId:X4}; commands 0x{serviceId + 1:X4} ({command.CharacteristicProperties}); " +
                        $"image 0x{serviceId + 2:X4} ({image.CharacteristicProperties}); MTU {session.MaxPduSize}.");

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
    /// Closes the link. The CCCD is not written to turn the notifications off: after 05 08 the tag may already have
    /// dropped the link, and that write would wait ~7 s. Releasing every object is enough for Windows to disconnect.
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
    /// Waits until Windows closes the link to the tag. The sources disconnect right after 05 08 and some tags refresh
    /// only when the link closes. Windows has no "disconnect": the link closes when no program holds objects of that
    /// device. Returns false when the link is still open after about 18 s.
    /// </summary>
    public static async Task<bool> WaitForDisconnectAsync(ulong address, CancellationToken cancellationToken)
    {
        // The WinRT objects let go of the device only when .NET releases them.
        GC.Collect();
        GC.WaitForPendingFinalizers();
        GC.Collect();

        // Each status read briefly makes a new reference to the device, and Windows closes the link only after some
        // time without references. So it reads seldom, with growing pauses (reading every half second kept the link
        // open).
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
    /// Whether Windows has a link open to the tag right now (from this or another program). Making a
    /// BluetoothLEDevice does not open a link; it only reads the status.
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
                // An uncached service lookup also opens the link.
                var result = await device
                    .GetGattServicesForUuidAsync(BluetoothUuidHelper.FromShortId(shortId), BluetoothCacheMode.Uncached)
                    .AsTask(cancellationToken);
                lastStatus = result.Status;

                if (result.Status == GattCommunicationStatus.Success && result.Services.Count > 0)
                {
                    // Release duplicate services, if there is more than one.
                    foreach (var extra in result.Services.Skip(1))
                    {
                        extra.Dispose();
                    }

                    return (result.Services[0], shortId);
                }

                if (result.Status != GattCommunicationStatus.Success)
                {
                    break; // the link failed: no point trying the other services now
                }
            }

            log?.Invoke($"Link not ready yet ({lastStatus}); attempt {attempt} of {attempts}.");
            await Task.Delay(TimeSpan.FromSeconds(1), cancellationToken);
        }

        throw new TagProtocolException(lastStatus == GattCommunicationStatus.Success
            ? "The tag has no FEF0 service (nor FDF0 or FCF0)."
            : $"Could not connect to the tag ({lastStatus}). Bring it closer to the PC and make sure no other program is connected to it.");
    }

    private static GattCharacteristic FindCharacteristic(IReadOnlyList<GattCharacteristic> characteristics, ushort shortId)
    {
        var uuid = BluetoothUuidHelper.FromShortId(shortId);
        return characteristics.FirstOrDefault(c => c.Uuid == uuid)
            ?? throw new TagProtocolException($"The tag has no characteristic 0x{shortId:X4}.");
    }

    private async Task EnableNotificationsAsync(CancellationToken cancellationToken)
    {
        if (!_command.CharacteristicProperties.HasFlag(GattCharacteristicProperties.Notify))
        {
            throw new TagProtocolException("The command characteristic does not allow notifications.");
        }

        var result = await _command
            .WriteClientCharacteristicConfigurationDescriptorWithResultAsync(GattClientCharacteristicConfigurationDescriptorValue.Notify)
            .AsTask(cancellationToken);
        if (result.Status != GattCommunicationStatus.Success)
        {
            throw new TagProtocolException($"Could not enable the notifications ({Describe(result)}).");
        }
    }

    /// <summary>Writes with response when the characteristic allows it; otherwise without.</summary>
    private static async Task WriteAsync(GattCharacteristic characteristic, byte[] data, CancellationToken cancellationToken)
    {
        var option = characteristic.CharacteristicProperties.HasFlag(GattCharacteristicProperties.Write)
            ? GattWriteOption.WriteWithResponse
            : GattWriteOption.WriteWithoutResponse;

        var result = await characteristic.WriteValueWithResultAsync(WinRtBuffers.ToBuffer(data), option).AsTask(cancellationToken);
        if (result.Status != GattCommunicationStatus.Success)
        {
            throw new TagProtocolException($"The write to the characteristic failed ({Describe(result)}).");
        }
    }

    private static string Describe(GattWriteResult result) =>
        result.ProtocolError is byte error ? $"{result.Status}, ATT error 0x{error:X2}" : result.Status.ToString();

    private void OnValueChanged(GattCharacteristic sender, GattValueChangedEventArgs args) =>
        _notifications.Writer.TryWrite(WinRtBuffers.ToBytes(args.CharacteristicValue));
}

/// <summary>Conversions between byte[] and IBuffer with DataReader and DataWriter.</summary>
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
