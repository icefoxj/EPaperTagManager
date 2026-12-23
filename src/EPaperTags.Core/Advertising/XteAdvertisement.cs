using System.Globalization;

namespace EPaperTags.Core.Advertising;

/// <summary>
/// The record a Poshiji (XTE) tag advertises after the manufacturer id 0x5258 (hass-ble-esl, xte/wire.py:
/// <c>parse_advertisement</c>; docs/design.md §3.2). The tag alternates it with a 2-byte <c>ff 01</c> payload under
/// the same id, which <see cref="Parse"/> rejects.
/// </summary>
/// <param name="RecordType">Byte 0: FD, FE, FC or 04.</param>
/// <param name="HardwareRevision">Byte 1.</param>
/// <param name="Firmware">Byte 2 as BCD major.minor, then byte 3: "4.0.2".</param>
/// <param name="DeviceNumber">Bytes 4–5, big-endian: the model (140 is the PSJ-213).</param>
/// <param name="BatteryPercent">Byte 6, at most 100.</param>
/// <param name="ChipType">The high nibble of byte 7.</param>
/// <param name="TxPower">The low nibble of byte 7.</param>
public sealed record XteAdvertisement(
    byte RecordType,
    byte HardwareRevision,
    string Firmware,
    int DeviceNumber,
    int BatteryPercent,
    int ChipType,
    int TxPower)
{
    /// <summary>Manufacturer id of the Poshiji tags ("XR" on the wire).</summary>
    public const ushort ManufacturerId = 0x5258;

    /// <summary>The record types hass-ble-esl accepts.</summary>
    public static readonly byte[] RecordTypes = [0xFD, 0xFE, 0xFC, 0x04];

    public const int MinimumLength = 8;

    /// <summary>Parses the manufacturer data (the company id taken off); null when it is not an XTE record.</summary>
    public static XteAdvertisement? Parse(ReadOnlySpan<byte> data)
    {
        if (data.Length < MinimumLength || Array.IndexOf(RecordTypes, data[0]) < 0)
        {
            return null;
        }

        return new XteAdvertisement(
            data[0],
            data[1],
            string.Create(CultureInfo.InvariantCulture, $"{data[2] >> 4}.{data[2] & 0x0F}.{data[3]}"),
            data[4] << 8 | data[5],
            Math.Min(100, (int)data[6]),
            data[7] >> 4,
            data[7] & 0x0F);
    }

    /// <summary>
    /// A Poshiji tag names itself after its address, the bytes in reverse order: "37391610591C" is the tag at
    /// 1C:59:10:16:39:37. Returns that address, or null when the name is not 12 hexadecimal digits.
    /// </summary>
    public static ulong? AddressFromName(string? name)
    {
        if (name is null || name.Length != 12
            || !ulong.TryParse(name, NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out ulong reversed))
        {
            return null;
        }

        ulong address = 0;
        for (int i = 0; i < 6; i++)
        {
            address = address << 8 | ((reversed >> (8 * i)) & 0xFF);
        }

        return address;
    }

    /// <summary>The name a Poshiji tag at this address advertises.</summary>
    public static string NameFromAddress(ulong address)
    {
        var text = new System.Text.StringBuilder(12);
        for (int i = 0; i < 6; i++)
        {
            text.Append(((address >> (8 * i)) & 0xFF).ToString("X2", CultureInfo.InvariantCulture));
        }

        return text.ToString();
    }
}
