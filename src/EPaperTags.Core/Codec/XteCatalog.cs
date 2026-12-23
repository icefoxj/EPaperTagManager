namespace EPaperTags.Core.Codec;

/// <summary>A Poshiji (XTE) model: its name on the label, the device number it advertises and its profile.</summary>
public sealed record XteModel(string Name, int DeviceNumber, TagProfile Profile);

/// <summary>
/// The Poshiji (XTE) models, from hass-ble-esl's catalogue (custom_components/ble_esl/esl_ble/xte/devices.py), each
/// verified there on a real tag; docs/design.md §3.2. The advertisement's device number picks the model. The drawing
/// is the tag as it is seen (landscape); the rotation turns it into the panel's buffer, counter-clockwise.
/// </summary>
public static class XteCatalog
{
    private static XteModel Model(string name, string size, int deviceNumber, int width, int height, int rotationCcw) =>
        new(name, deviceNumber, new TagProfile($"{name} {size} BWRY {width}×{height}", width, height, rotationCcw, false,
            false, ColorMode.BlackWhiteRedYellow, PayloadFormat.Xtek, height));

    /// <summary>The models, the PSJ-213 (tried in this project) first.</summary>
    public static readonly IReadOnlyList<XteModel> Models =
    [
        Model("PSJ-213", "2.13\"", 140, 250, 122, 90),
        Model("PSJ-266", "2.66\"", 156, 296, 152, 270),
        Model("PSJ-290", "2.9\"", 154, 296, 128, 270),
        Model("PSJ-420", "4.2\"", 153, 400, 300, 0),
        Model("PSJ-750", "7.5\"", 176, 800, 480, 0),
    ];

    /// <summary>
    /// Device numbers whose pixel layout groups the 2-bit codes into nibbles (hass-ble-esl const.py): not
    /// implemented, so a send to them is refused before connecting.
    /// </summary>
    public static readonly IReadOnlySet<int> UnsupportedPacking = new HashSet<int> { 97, 102, 106, 109, 119, 122 };

    public static XteModel? ByDeviceNumber(int deviceNumber) => Models.FirstOrDefault(m => m.DeviceNumber == deviceNumber);

    /// <summary>"PSJ-213" (also "psj213"); null when it is not a known model.</summary>
    public static XteModel? ByName(string? text)
    {
        if (string.IsNullOrWhiteSpace(text))
        {
            return null;
        }

        string key = text.Trim().Replace("-", "", StringComparison.Ordinal);
        return Models.FirstOrDefault(m => string.Equals(m.Name.Replace("-", "", StringComparison.Ordinal), key,
            StringComparison.OrdinalIgnoreCase));
    }

    /// <summary>The model a device number stands for, or a clear error.</summary>
    public static XteModel ForDeviceNumber(int deviceNumber) =>
        ByDeviceNumber(deviceNumber) ?? throw new NotSupportedException(UnsupportedPacking.Contains(deviceNumber)
            ? $"This Poshiji tag (device number {deviceNumber}) packs its pixels in another layout, which is not supported."
            : $"This Poshiji tag advertises device number {deviceNumber}, which is not in the catalogue. Write its model " +
              $"(for example PSJ-213) as its type in the tag list if the size matches one of: " +
              $"{string.Join(", ", Models.Select(m => $"{m.Name} {m.Profile.Width}×{m.Profile.Height}"))}.");
}
