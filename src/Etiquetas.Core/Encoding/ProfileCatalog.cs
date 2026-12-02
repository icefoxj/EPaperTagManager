namespace Etiquetas.Core.Encoding;

/// <summary>O perfil escolhido e de onde veio.</summary>
public sealed record ProfileLookup(TagProfile Profile, string Origin);

/// <summary>
/// Modelos conhecidos, tirados do catálogo do hass-ble-esl
/// (referencias/hass-ble-esl/custom_components/ble_esl/esl_ble/picksmart/devices.py).
/// Só entram os modelos a preto e branco ou BWR, sem compressão QuickLZ verdadeira.
/// </summary>
public static class ProfileCatalog
{
    private static readonly Dictionary<int, TagProfile> Models = new()
    {
        [0x000B] = new("2,1\" BWR 212×104", 212, 104, 270, true, false, ColorMode.BlackWhiteRed, PayloadFormat.Planes, 104),
        // O gicisky-tag desenha só 122 linhas neste modelo; as 6 de baixo ficam fora do ecrã.
        [0x010B] = new("2,1\" BWR 250×128", 250, 128, 270, true, false, ColorMode.BlackWhiteRed, PayloadFormat.Planes, 122),
        [0x0028] = new("2,9\" BW 296×128", 296, 128, 90, false, false, ColorMode.BlackWhite, PayloadFormat.Planes, 128),
        [0x0033] = new("2,9\" BWR 296×128", 296, 128, 90, false, false, ColorMode.BlackWhiteRed, PayloadFormat.Planes, 128),
        [0x004B] = new("4,2\" BWR 400×300", 400, 300, 0, false, false, ColorMode.BlackWhiteRed, PayloadFormat.Planes, 300),
    };

    public static IReadOnlyDictionary<int, TagProfile> Known => Models;

    /// <summary>
    /// Procura o modelo pelos 14 bits de baixo do tipo (como o hass-ble-esl). Se não o
    /// conhecer, calcula o perfil com o <c>decodeTypes</c> do atc1441.
    /// </summary>
    public static ProfileLookup ForType(ushort typeCode)
    {
        int deviceId = typeCode & 0x3FFF;
        if (Models.TryGetValue(deviceId, out var profile))
        {
            return new ProfileLookup(profile, $"catálogo do hass-ble-esl (modelo 0x{deviceId:X4})");
        }

        return new ProfileLookup(TypeDecoder.Decode(typeCode).ToProfile(), "decodeTypes do atc1441");
    }
}
