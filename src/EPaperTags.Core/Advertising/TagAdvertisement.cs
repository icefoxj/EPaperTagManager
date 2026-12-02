using System.Globalization;

namespace EPaperTags.Core.Advertising;

/// <summary>
/// The 5 bytes a tag advertises after the manufacturer id 0x5053
/// (hass-ble-esl, wire.py: <c>parse_advertisement</c>).
/// </summary>
/// <param name="TypeCode">Type = (byte 4 &lt;&lt; 8) | byte 0, the same code as atc1441's uploader.</param>
/// <param name="DeviceId">The low 14 bits of the type, which identify the model in hass-ble-esl's catalogue.</param>
/// <param name="BatteryVolts">Byte 1 in tenths of a volt.</param>
/// <param name="Firmware">(byte 2 &lt;&lt; 8) | byte 3.</param>
public sealed record TagAdvertisement(ushort TypeCode, int DeviceId, double BatteryVolts, ushort Firmware)
{
    /// <summary>Manufacturer id used by the tags.</summary>
    public const ushort ManufacturerId = 0x5053;

    /// <summary>Services hass-ble-esl recognises as PickSmart (const.py).</summary>
    public static readonly ushort[] ServiceShortIds = [0xFEF0, 0xFDF0, 0xFCF0];

    /// <summary>Parses the manufacturer data; null when it is not 5 bytes long.</summary>
    public static TagAdvertisement? Parse(ReadOnlySpan<byte> data)
    {
        if (data.Length != 5)
        {
            return null;
        }

        ushort type = (ushort)(data[4] << 8 | data[0]);
        return new TagAdvertisement(type, type & 0x3FFF, data[1] / 10.0, (ushort)(data[2] << 8 | data[3]));
    }
}

/// <summary>Bluetooth addresses of the tags.</summary>
public static class TagAddress
{
    /// <summary>
    /// According to gicisky-tag's README, a tag named "NEMRxxyyzzkk" has the address FF:FF:xx:yy:zz:kk.
    /// Returns null when the name does not follow that pattern.
    /// </summary>
    public static ulong? FromName(string? name)
    {
        if (name is null || name.Length != 12 || !name.StartsWith("NEMR", StringComparison.OrdinalIgnoreCase))
        {
            return null;
        }

        return ulong.TryParse(name.AsSpan(4), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out ulong low)
            ? 0xFFFF_0000_0000UL | low
            : null;
    }

    /// <summary>Accepts "FF:FF:92:94:39:40", "FF-FF-92-94-39-40" or "FFFF92943940".</summary>
    public static ulong? Parse(string text)
    {
        string hex = text.Replace(":", "").Replace("-", "").Trim();
        if (hex.Length != 12)
        {
            return null;
        }

        return ulong.TryParse(hex, NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out ulong address)
            ? address
            : null;
    }

    /// <summary>Writes the address as "FF:FF:92:94:39:40".</summary>
    public static string Format(ulong address)
    {
        var parts = new string[6];
        for (int i = 0; i < 6; i++)
        {
            parts[i] = ((address >> (8 * (5 - i))) & 0xFF).ToString("X2", CultureInfo.InvariantCulture);
        }

        return string.Join(':', parts);
    }
}
