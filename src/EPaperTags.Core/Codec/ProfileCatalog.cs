using System.Globalization;

namespace EPaperTags.Core.Codec;

/// <summary>The chosen profile and where it came from.</summary>
public sealed record ProfileLookup(TagProfile Profile, string Origin);

/// <summary>
/// Known models, from hass-ble-esl's catalogue (custom_components/ble_esl/esl_ble/picksmart/devices.py). Only the
/// black-and-white and BWR models without real QuickLZ compression are listed.
/// </summary>
public static class ProfileCatalog
{
    private static readonly Dictionary<int, TagProfile> Models = new()
    {
        [0x000B] = new("2.1\" BWR 212×104", 212, 104, 270, true, false, ColorMode.BlackWhiteRed, PayloadFormat.Planes, 104),
        // gicisky-tag draws only 122 rows on this model; the bottom 6 are off the screen.
        [0x010B] = new("2.1\" BWR 250×128", 250, 128, 270, true, false, ColorMode.BlackWhiteRed, PayloadFormat.Planes, 122),
        [0x0028] = new("2.9\" BW 296×128", 296, 128, 90, false, false, ColorMode.BlackWhite, PayloadFormat.Planes, 128),
        [0x0033] = new("2.9\" BWR 296×128", 296, 128, 90, false, false, ColorMode.BlackWhiteRed, PayloadFormat.Planes, 128),
        [0x004B] = new("4.2\" BWR 400×300", 400, 300, 0, false, false, ColorMode.BlackWhiteRed, PayloadFormat.Planes, 300),
    };

    public static IReadOnlyDictionary<int, TagProfile> Known => Models;

    /// <summary>
    /// Looks the model up by the low 14 bits of the type (as hass-ble-esl does). When it is not known, the profile is
    /// computed with atc1441's <c>decodeTypes</c>.
    /// </summary>
    public static ProfileLookup ForType(ushort typeCode)
    {
        int deviceId = typeCode & 0x3FFF;
        if (Models.TryGetValue(deviceId, out var profile))
        {
            return new ProfileLookup(profile, $"hass-ble-esl catalogue (model 0x{deviceId:X4})");
        }

        return new ProfileLookup(TypeDecoder.Decode(typeCode).ToProfile(), "atc1441 decodeTypes");
    }

    /// <summary>The type codes offered in pickers (the two confirmed tags first).</summary>
    public static readonly ushort[] PickerTypes = [0x0033, 0x410B, 0x000B, 0x0028, 0x004B, 0x402B];

    /// <summary>Parses "0033", "0x410B" or "410b".</summary>
    public static ushort? ParseType(string? text)
    {
        if (string.IsNullOrWhiteSpace(text))
        {
            return null;
        }

        string hex = text.Trim();
        if (hex.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
        {
            hex = hex[2..];
        }

        return ushort.TryParse(hex, NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out ushort type) ? type : null;
    }

    /// <summary>Parses a scan canvas size such as "128x296" (also with × or *).</summary>
    public static (int Width, int Height)? ParseSize(string? text)
    {
        if (string.IsNullOrWhiteSpace(text))
        {
            return null;
        }

        var parts = text.Split(['x', 'X', '×', '*'], StringSplitOptions.TrimEntries);
        return parts.Length == 2
               && int.TryParse(parts[0], NumberStyles.None, CultureInfo.InvariantCulture, out int w)
               && int.TryParse(parts[1], NumberStyles.None, CultureInfo.InvariantCulture, out int h)
               && w > 0 && h > 0
            ? (w, h)
            : null;
    }
}
