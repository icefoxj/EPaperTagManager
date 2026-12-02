using System.Globalization;

namespace Etiquetas.Core.Advertising;

/// <summary>
/// Os 5 bytes que a etiqueta anuncia depois do identificador de fabricante 0x5053
/// (hass-ble-esl, wire.py: <c>parse_advertisement</c>).
/// </summary>
/// <param name="TypeCode">Tipo = (byte 4 &lt;&lt; 8) | byte 0, o mesmo código do uploader do atc1441.</param>
/// <param name="DeviceId">Os 14 bits de baixo do tipo, que identificam o modelo no catálogo do hass-ble-esl.</param>
/// <param name="BatteryVolts">Byte 1 em décimas de volt.</param>
/// <param name="Firmware">(byte 2 &lt;&lt; 8) | byte 3.</param>
public sealed record TagAdvertisement(ushort TypeCode, int DeviceId, double BatteryVolts, ushort Firmware)
{
    /// <summary>Identificador de fabricante usado pelas etiquetas.</summary>
    public const ushort ManufacturerId = 0x5053;

    /// <summary>Serviços que o hass-ble-esl reconhece como PickSmart (const.py).</summary>
    public static readonly ushort[] ServiceShortIds = [0xFEF0, 0xFDF0, 0xFCF0];

    /// <summary>Interpreta os dados de fabricante; devolve null se não tiverem 5 bytes.</summary>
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

/// <summary>Endereços Bluetooth das etiquetas.</summary>
public static class TagAddress
{
    /// <summary>
    /// Segundo o README do gicisky-tag, uma etiqueta chamada "NEMRxxyyzzkk" tem o endereço
    /// FF:FF:xx:yy:zz:kk. Devolve null se o nome não seguir esse padrão.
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

    /// <summary>Aceita "FF:FF:92:94:39:40", "FF-FF-92-94-39-40" ou "FFFF92943940".</summary>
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

    /// <summary>Escreve o endereço como "FF:FF:92:94:39:40".</summary>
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
