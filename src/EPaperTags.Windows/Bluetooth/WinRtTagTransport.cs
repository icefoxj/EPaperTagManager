using System.Threading.Channels;
using EPaperTags.Core.Advertising;
using EPaperTags.Core.Codec;
using EPaperTags.Core.Protocol;
using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.GenericAttributeProfile;
using Windows.Storage.Streams;

namespace EPaperTags.Windows.Bluetooth;

/// <summary>
/// A real link to a tag through the WinRT Bluetooth APIs. No pairing: it connects by address. PickSmart: commands and
/// notifications on FEF1, the image on FEF2. Poshiji (XTE): every frame on the write characteristic, without
/// response, and the replies on the notify characteristic (docs/design.md §3.2).
/// </summary>
public sealed class WinRtTagTransport : ITagTransport
{
    private readonly BluetoothLEDevice _device;
    private readonly GattSession _session;
    private readonly GattDeviceService _service;
    private readonly GattCharacteristic _command;
    private readonly GattCharacteristic _image;
    private readonly GattCharacteristic _notify;
    private readonly bool _withoutResponse;
    private readonly Channel<byte[]> _notifications = Channel.CreateUnbounded<byte[]>();

    private WinRtTagTransport(
        BluetoothLEDevice device,
        GattSession session,
        GattDeviceService service,
        GattCharacteristic command,
        GattCharacteristic image,
        GattCharacteristic notify,
        bool withoutResponse)
    {
        _device = device;
        _session = session;
        _service = service;
        _command = command;
        _image = image;
        _notify = notify;
        _withoutResponse = withoutResponse;

        // The handler must be registered before the notifications are enabled.
        _notify.ValueChanged += OnValueChanged;
    }

    /// <summary>MTU − 3 (the ATT header of a write).</summary>
    public int? MaxWriteSize => _session.MaxPduSize - 3;

    /// <summary>
    /// Connects to the tag. Windows finds an unpaired device only when it showed up in a recent scan
    /// (FromBluetoothAddressAsync returns null otherwise).
    /// </summary>
    public static Task<WinRtTagTransport> ConnectAsync(ulong address, Action<string>? log, CancellationToken cancellationToken) =>
        ConnectAsync(address, TagProtocol.PickSmart, log, cancellationToken);

    /// <inheritdoc cref="ConnectAsync(ulong, Action{string}?, CancellationToken)"/>
    public static async Task<WinRtTagTransport> ConnectAsync(ulong address, TagProtocol protocol, Action<string>? log,
        CancellationToken cancellationToken)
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

            Guid[] services = protocol == TagProtocol.Xte
                ? [XtePackets.ServiceUuid]
                : [.. TagAdvertisement.ServiceShortIds.Select(id => BluetoothUuidHelper.FromShortId(id))];
            (service, Guid serviceUuid) = await FindServiceAsync(device, services, log, cancellationToken);

            var result = await service.GetCharacteristicsAsync(BluetoothCacheMode.Uncached).AsTask(cancellationToken);
            if (result.Status != GattCommunicationStatus.Success)
            {
                throw new TagProtocolException($"Could not read the tag's characteristics ({result.Status}).");
            }

            if (protocol == TagProtocol.Xte)
            {
                var write = FindCharacteristic(result.Characteristics, XtePackets.WriteUuid);
                var notify = FindCharacteristic(result.Characteristics, XtePackets.NotifyUuid);
                log?.Invoke($"XTE service; write ({write.CharacteristicProperties}); notify ({notify.CharacteristicProperties}); " +
                            $"MTU {session.MaxPduSize}.");
                bool withoutResponse = write.CharacteristicProperties.HasFlag(GattCharacteristicProperties.WriteWithoutResponse);
                transport = new WinRtTagTransport(device, session, service, write, write, notify, withoutResponse);
            }
            else
            {
                // With service FEF0 the commands are on FEF1 and the image on FEF2.
                ushort serviceId = (ushort)BluetoothUuidHelper.TryGetShortId(serviceUuid)!.Value;
                var command = FindCharacteristic(result.Characteristics, BluetoothUuidHelper.FromShortId((ushort)(serviceId + 1)));
                var image = FindCharacteristic(result.Characteristics, BluetoothUuidHelper.FromShortId((ushort)(serviceId + 2)));
                log?.Invoke($"Service 0x{serviceId:X4}; commands 0x{serviceId + 1:X4} ({command.CharacteristicProperties}); " +
                            $"image 0x{serviceId + 2:X4} ({image.CharacteristicProperties}); MTU {session.MaxPduSize}.");
                transport = new WinRtTagTransport(device, session, service, command, image, command, false);
            }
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
        WriteAsync(_command, data, _withoutResponse, cancellationToken);

    public Task WriteImageAsync(byte[] data, CancellationToken cancellationToken) =>
        WriteAsync(_image, data, _withoutResponse, cancellationToken);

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
        _notify.ValueChanged -= OnValueChanged;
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

    private static async Task<(GattDeviceService Service, Guid Uuid)> FindServiceAsync(
        BluetoothLEDevice device,
        Guid[] uuids,
        Action<string>? log,
        CancellationToken cancellationToken)
    {
        const int attempts = 3;
        GattCommunicationStatus lastStatus = GattCommunicationStatus.Unreachable;

        for (int attempt = 1; attempt <= attempts; attempt++)
        {
            foreach (Guid uuid in uuids)
            {
                // An uncached service lookup also opens the link.
                var result = await device
                    .GetGattServicesForUuidAsync(uuid, BluetoothCacheMode.Uncached)
                    .AsTask(cancellationToken);
                lastStatus = result.Status;

                if (result.Status == GattCommunicationStatus.Success && result.Services.Count > 0)
                {
                    // Release duplicate services, if there is more than one.
                    foreach (var extra in result.Services.Skip(1))
                    {
                        extra.Dispose();
                    }

                    return (result.Services[0], uuid);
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
            ? uuids.Contains(XtePackets.ServiceUuid)
                ? "The tag has no XTE service: is it a Poshiji tag? Check its type in the tag list."
                : "The tag has no FEF0 service (nor FDF0 or FCF0): is it a PickSmart tag? Check its type in the tag list."
            : $"Could not connect to the tag ({lastStatus}). Bring it closer to the PC and make sure no other program is connected to it.");
    }

    private static GattCharacteristic FindCharacteristic(IReadOnlyList<GattCharacteristic> characteristics, Guid uuid) =>
        characteristics.FirstOrDefault(c => c.Uuid == uuid)
        ?? throw new TagProtocolException(BluetoothUuidHelper.TryGetShortId(uuid) is uint shortId
            ? $"The tag has no characteristic 0x{shortId:X4}."
            : $"The tag has no characteristic {uuid}.");

    private async Task EnableNotificationsAsync(CancellationToken cancellationToken)
    {
        if (!_notify.CharacteristicProperties.HasFlag(GattCharacteristicProperties.Notify))
        {
            throw new TagProtocolException("The tag's reply characteristic does not allow notifications.");
        }

        var result = await _notify
            .WriteClientCharacteristicConfigurationDescriptorWithResultAsync(GattClientCharacteristicConfigurationDescriptorValue.Notify)
            .AsTask(cancellationToken);
        if (result.Status != GattCommunicationStatus.Success)
        {
            throw new TagProtocolException($"Could not enable the notifications ({Describe(result)}).");
        }
    }

    /// <summary>
    /// PickSmart: with response when the characteristic allows it, otherwise without. XTE: without response, as
    /// hass-ble-esl writes.
    /// </summary>
    private static async Task WriteAsync(GattCharacteristic characteristic, byte[] data, bool withoutResponse,
        CancellationToken cancellationToken)
    {
        var option = !withoutResponse && characteristic.CharacteristicProperties.HasFlag(GattCharacteristicProperties.Write)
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
