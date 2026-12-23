using System.Globalization;

namespace EPaperTags.Core.Codec;

/// <summary>
/// A tag's type as the tag list and the options write it (docs/design.md §7): a PickSmart type code in hexadecimal
/// ("0033", "410B") or a Poshiji model ("PSJ-213"). <see cref="Code"/> is the PickSmart type code or the Poshiji device
/// number.
/// </summary>
public readonly record struct TagType(TagProtocol Protocol, int Code)
{
    /// <summary>A PickSmart type.</summary>
    public static TagType PickSmart(ushort typeCode) => new(TagProtocol.PickSmart, typeCode);

    /// <summary>A Poshiji type, by the device number it advertises.</summary>
    public static TagType Xte(int deviceNumber) => new(TagProtocol.Xte, deviceNumber);

    /// <summary>
    /// Parses "0033", "0x410B", "PSJ-213" (also "psj213") or "XTE 140" (a device number not in the catalogue).
    /// Null when the text is none of them.
    /// </summary>
    public static TagType? Parse(string? text)
    {
        if (string.IsNullOrWhiteSpace(text))
        {
            return null;
        }

        if (XteCatalog.ByName(text) is { } model)
        {
            return Xte(model.DeviceNumber);
        }

        string trimmed = text.Trim();
        if (trimmed.StartsWith("XTE", StringComparison.OrdinalIgnoreCase))
        {
            return int.TryParse(trimmed.AsSpan(3).Trim(), NumberStyles.None, CultureInfo.InvariantCulture, out int number)
                   && number is > 0 and <= 0xFFFF
                ? Xte(number)
                : null;
        }

        return ProfileCatalog.ParseType(trimmed) is ushort code ? PickSmart(code) : null;
    }

    /// <summary>The profile and where it came from; a Poshiji device number outside the catalogue throws.</summary>
    public ProfileLookup Lookup() => Protocol == TagProtocol.Xte
        ? new ProfileLookup(XteCatalog.ForDeviceNumber(Code).Profile, "hass-ble-esl XTE catalogue")
        : ProfileCatalog.ForType((ushort)Code);

    /// <summary>"0033" or "PSJ-213" (or "XTE 97" for a device number not in the catalogue): what the tag list holds.</summary>
    public override string ToString() => Protocol == TagProtocol.Xte
        ? XteCatalog.ByDeviceNumber(Code)?.Name ?? string.Create(CultureInfo.InvariantCulture, $"XTE {Code}")
        : Code.ToString("X4", CultureInfo.InvariantCulture);

    /// <summary>For messages: "type 0x0033" or "Poshiji PSJ-213 (device 140)".</summary>
    public string Describe() => Protocol == TagProtocol.Xte
        ? string.Create(CultureInfo.InvariantCulture, $"Poshiji {this} (device {Code})")
        : string.Create(CultureInfo.InvariantCulture, $"type 0x{Code:X4}");
}
