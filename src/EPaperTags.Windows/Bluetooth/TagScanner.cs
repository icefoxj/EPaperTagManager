using System.Collections.Concurrent;
using EPaperTags.Core.Advertising;
using EPaperTags.Core.Codec;
using EPaperTags.Core.Registry;
using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.Advertisement;

namespace EPaperTags.Windows.Bluetooth;

/// <summary>A tag seen during a scan.</summary>
/// <param name="Address">Bluetooth address.</param>
/// <param name="Name">Advertised name (it may come only in the scan response).</param>
/// <param name="Rssi">Signal strength in dBm.</param>
/// <param name="Advertisement">Manufacturer data 0x5053, when the advertisement carried it.</param>
/// <param name="AdvertisesPickSmartService">True when the advertisement carried service FEF0, FDF0 or FCF0.</param>
/// <param name="SeenAt">When it was last heard.</param>
/// <param name="Xte">Manufacturer data 0x5258 of a Poshiji tag, when the advertisement carried it.</param>
public sealed record FoundTag(
    ulong Address,
    string? Name,
    short Rssi,
    TagAdvertisement? Advertisement,
    bool AdvertisesPickSmartService,
    DateTimeOffset SeenAt,
    XteAdvertisement? Xte = null)
{
    /// <summary>The type the advertisement gave (a PickSmart code or a Poshiji device number), if any.</summary>
    public TagType? AdvertisedType => TagRegistry.AdvertisedType(Advertisement, Xte);

    /// <summary>"0033", "PSJ-213" or "—".</summary>
    public string TypeText => AdvertisedType?.ToString() ?? "—";

    /// <summary>"3.0 V" (PickSmart), "99 %" (Poshiji) or "—".</summary>
    public string BatteryText => Xte is { } x ? $"{x.BatteryPercent} %"
        : Advertisement is { } a ? $"{a.BatteryVolts:0.0} V"
        : "—";
}

/// <summary>A scan's result: the tags and how many Bluetooth devices were seen in all.</summary>
public sealed record ScanResult(IReadOnlyList<FoundTag> Tags, int DevicesSeen);

/// <summary>Finds tags with Windows' BluetoothLEAdvertisementWatcher.</summary>
public static class TagScanner
{
    private static readonly Guid[] ServiceUuids =
        TagAdvertisement.ServiceShortIds.Select(id => BluetoothUuidHelper.FromShortId(id)).ToArray();

    /// <summary>
    /// Whether an advertised name looks like a PickSmart tag's (NEMR... or PICKSMART). Poshiji tags are known by their
    /// manufacturer data: their names (the address reversed) look like any 12 hexadecimal digits.
    /// </summary>
    public static bool IsTagName(string? name) =>
        name is not null && (name.StartsWith("NEMR", StringComparison.OrdinalIgnoreCase)
                             || name.Equals("PICKSMART", StringComparison.OrdinalIgnoreCase));

    /// <summary>
    /// Scans for <paramref name="duration"/>, or until <paramref name="stopWhen"/> returns true. Besides the tags
    /// recognised by name, manufacturer data or service, the device with address <paramref name="includeAddress"/>
    /// is always included. <paramref name="onFound"/> hears every update as it comes.
    /// </summary>
    public static async Task<ScanResult> ScanAsync(
        TimeSpan duration,
        Func<FoundTag, bool>? stopWhen,
        ulong? includeAddress,
        CancellationToken cancellationToken,
        Action<FoundTag>? onFound = null)
    {
        var found = new ConcurrentDictionary<ulong, FoundTag>();
        var seen = new ConcurrentDictionary<ulong, byte>();
        var stopRequested = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        BluetoothError stopError = BluetoothError.Success;

        // Active scan: asks for the scan response, where these tags usually put their name.
        var watcher = new BluetoothLEAdvertisementWatcher { ScanningMode = BluetoothLEScanningMode.Active };

        watcher.Received += (_, e) =>
        {
            seen.TryAdd(e.BluetoothAddress, 0);
            string? name = string.IsNullOrEmpty(e.Advertisement.LocalName) ? null : e.Advertisement.LocalName;
            var manufacturer = e.Advertisement.GetManufacturerDataByCompanyId(TagAdvertisement.ManufacturerId);
            TagAdvertisement? advertisement = manufacturer.Count > 0
                ? TagAdvertisement.Parse(WinRtBuffers.ToBytes(manufacturer[0].Data))
                : null;
            // A Poshiji tag alternates its record with a 2-byte "ff 01" under the same id: Parse rejects that one.
            XteAdvertisement? xte = null;
            foreach (var section in e.Advertisement.GetManufacturerDataByCompanyId(XteAdvertisement.ManufacturerId))
            {
                xte ??= XteAdvertisement.Parse(WinRtBuffers.ToBytes(section.Data));
            }

            bool hasService = e.Advertisement.ServiceUuids.Any(uuid => ServiceUuids.Contains(uuid));

            bool relevant = IsTagName(name) || advertisement is not null || xte is not null || hasService
                || e.BluetoothAddress == includeAddress || found.ContainsKey(e.BluetoothAddress);
            if (!relevant)
            {
                return;
            }

            // A device sends several packets (advertisement and scan response): their information is merged.
            var now = DateTimeOffset.Now;
            var tag = found.AddOrUpdate(
                e.BluetoothAddress,
                _ => new FoundTag(e.BluetoothAddress, name, e.RawSignalStrengthInDBm, advertisement, hasService, now, xte),
                (_, old) => old with
                {
                    Name = name ?? old.Name,
                    Rssi = e.RawSignalStrengthInDBm,
                    Advertisement = advertisement ?? old.Advertisement,
                    Xte = xte ?? old.Xte,
                    AdvertisesPickSmartService = old.AdvertisesPickSmartService || hasService,
                    SeenAt = now,
                });

            onFound?.Invoke(tag);
            if (stopWhen?.Invoke(tag) == true)
            {
                stopRequested.TrySetResult();
            }
        };

        watcher.Stopped += (_, e) =>
        {
            if (e.Error != BluetoothError.Success)
            {
                stopError = e.Error;
                stopRequested.TrySetResult();
            }
        };

        watcher.Start();
        try
        {
            await Task.WhenAny(stopRequested.Task, Task.Delay(duration, cancellationToken));
            cancellationToken.ThrowIfCancellationRequested();
        }
        finally
        {
            watcher.Stop();
        }

        if (stopError != BluetoothError.Success)
        {
            throw new InvalidOperationException(stopError switch
            {
                BluetoothError.RadioNotAvailable => "Bluetooth is off, or the PC has no Bluetooth adapter.",
                BluetoothError.DisabledByPolicy or BluetoothError.DisabledByUser => "Bluetooth is blocked in Windows' settings.",
                _ => $"The Bluetooth scan stopped with error {stopError}.",
            });
        }

        return new ScanResult(found.Values.OrderByDescending(tag => tag.Rssi).ToList(), seen.Count);
    }
}
