using System.Collections.Concurrent;
using Etiquetas.Core.Advertising;
using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.Advertisement;

namespace Etiquetas.Cli.Bluetooth;

/// <summary>Uma etiqueta vista durante a procura.</summary>
/// <param name="Address">Endereço Bluetooth.</param>
/// <param name="Name">Nome anunciado (pode vir só na resposta ao scan ativo).</param>
/// <param name="Rssi">Força do sinal em dBm.</param>
/// <param name="Advertisement">Dados de fabricante 0x5053, se vieram no anúncio.</param>
/// <param name="AdvertisesPickSmartService">Verdadeiro se o anúncio trouxe o serviço FEF0, FDF0 ou FCF0.</param>
public sealed record FoundTag(
    ulong Address,
    string? Name,
    short Rssi,
    TagAdvertisement? Advertisement,
    bool AdvertisesPickSmartService);

/// <summary>Resultado da procura: as etiquetas e quantos aparelhos Bluetooth foram vistos no total.</summary>
public sealed record ScanResult(IReadOnlyList<FoundTag> Tags, int DevicesSeen);

/// <summary>Procura etiquetas com o BluetoothLEAdvertisementWatcher do Windows.</summary>
public static class TagScanner
{
    private static readonly Guid[] ServiceUuids =
        TagAdvertisement.ServiceShortIds.Select(id => BluetoothUuidHelper.FromShortId(id)).ToArray();

    /// <summary>
    /// Procura durante <paramref name="duration"/>, ou até <paramref name="stopWhen"/> devolver
    /// verdadeiro. Além das etiquetas reconhecidas pelo nome, pelos dados de fabricante ou pelo
    /// serviço, inclui sempre o aparelho com o endereço <paramref name="includeAddress"/>.
    /// </summary>
    public static async Task<ScanResult> ScanAsync(
        TimeSpan duration,
        Func<FoundTag, bool>? stopWhen,
        ulong? includeAddress,
        CancellationToken cancellationToken)
    {
        var found = new ConcurrentDictionary<ulong, FoundTag>();
        var seen = new ConcurrentDictionary<ulong, byte>();
        var stopRequested = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        BluetoothError stopError = BluetoothError.Success;

        // Scan ativo: pede a resposta ao scan, onde estas etiquetas costumam pôr o nome.
        var watcher = new BluetoothLEAdvertisementWatcher { ScanningMode = BluetoothLEScanningMode.Active };

        watcher.Received += (_, e) =>
        {
            seen.TryAdd(e.BluetoothAddress, 0);
            string? name = string.IsNullOrEmpty(e.Advertisement.LocalName) ? null : e.Advertisement.LocalName;
            var manufacturer = e.Advertisement.GetManufacturerDataByCompanyId(TagAdvertisement.ManufacturerId);
            TagAdvertisement? advertisement = manufacturer.Count > 0
                ? TagAdvertisement.Parse(WinRtBuffers.ToBytes(manufacturer[0].Data))
                : null;
            bool hasService = e.Advertisement.ServiceUuids.Any(uuid => ServiceUuids.Contains(uuid));
            bool nameMatches = name is not null
                && (name.StartsWith("NEMR", StringComparison.OrdinalIgnoreCase)
                    || name.Equals("PICKSMART", StringComparison.OrdinalIgnoreCase));

            bool relevant = nameMatches || advertisement is not null || hasService
                || e.BluetoothAddress == includeAddress || found.ContainsKey(e.BluetoothAddress);
            if (!relevant)
            {
                return;
            }

            // O mesmo aparelho manda vários pacotes (anúncio e resposta ao scan): junta-se a informação.
            var tag = found.AddOrUpdate(
                e.BluetoothAddress,
                _ => new FoundTag(e.BluetoothAddress, name, e.RawSignalStrengthInDBm, advertisement, hasService),
                (_, old) => old with
                {
                    Name = name ?? old.Name,
                    Rssi = e.RawSignalStrengthInDBm,
                    Advertisement = advertisement ?? old.Advertisement,
                    AdvertisesPickSmartService = old.AdvertisesPickSmartService || hasService,
                });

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
                BluetoothError.RadioNotAvailable => "O Bluetooth está desligado ou o PC não tem adaptador Bluetooth.",
                BluetoothError.DisabledByPolicy or BluetoothError.DisabledByUser => "O Bluetooth está bloqueado nas definições do Windows.",
                _ => $"A procura Bluetooth parou com o erro {stopError}.",
            });
        }

        return new ScanResult(found.Values.OrderByDescending(tag => tag.Rssi).ToList(), seen.Count);
    }
}
