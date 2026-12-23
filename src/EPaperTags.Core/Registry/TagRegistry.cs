using System.Globalization;
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using EPaperTags.Core.Advertising;
using EPaperTags.Core.Codec;

namespace EPaperTags.Core.Registry;

/// <summary>One known tag (docs/design.md §7).</summary>
/// <param name="Name">The advertised name (NEMR92943940, or 37391610591C for a Poshiji tag).</param>
/// <param name="Description">A note for people.</param>
/// <param name="Type">
/// The type: a PickSmart code in hexadecimal (0033) or a Poshiji model (PSJ-213); null to take it from the advertisement.
/// </param>
/// <param name="Mirror">Overrides the profile's mirror; null keeps it.</param>
/// <param name="Resolution">Overrides the scan canvas ("128x296"); null keeps it.</param>
/// <param name="Shift">Rows to move the image down (negative: up).</param>
/// <param name="Invert">Turn the image 180°.</param>
/// <param name="Address">The Bluetooth address when the name does not give it (FF:FF:92:94:39:40).</param>
public sealed record TagEntry(
    string Name,
    string? Description = null,
    string? Type = null,
    bool? Mirror = null,
    string? Resolution = null,
    int Shift = 0,
    bool Invert = false,
    string? Address = null)
{
    /// <summary>
    /// The address: the one written, else the one in a NEMR name, else, unless the type is a PickSmart one, the one a
    /// Poshiji name gives (its address bytes reversed).
    /// </summary>
    public ulong? BluetoothAddress => (Address is null ? null : TagAddress.Parse(Address))
        ?? TagAddress.FromName(Name)
        ?? (ParsedType is null or { Protocol: TagProtocol.Xte } ? XteAdvertisement.AddressFromName(Name) : null);

    /// <summary>The PickSmart type code; null when the type is not given or is a Poshiji model.</summary>
    public ushort? TypeCode => ParsedType is { Protocol: TagProtocol.PickSmart } t ? (ushort)t.Code : null;

    /// <summary>The type, either protocol; null when it is not given (or not readable).</summary>
    public TagType? ParsedType => TagType.Parse(Type);
}

/// <summary>
/// Which type (and overrides) each tag has, by its advertised name: <c>tags.json</c>. Names compare without case.
/// Reads the old <c>etiquetas.json</c> keys too.
/// </summary>
public sealed class TagRegistry
{
    public const string FileName = "tags.json";

    private readonly List<TagEntry> _entries = [];

    /// <summary>Where the file is read from and saved to (null: in memory only).</summary>
    public string? Path { get; private set; }

    public IReadOnlyList<TagEntry> Entries => _entries;

    /// <summary>The two tags of the project (tag A 2.9" 0033, tag B 2.1" 410B), used when there is no file.</summary>
    public static readonly TagEntry[] BuiltIn =
    [
        new("NEMR92943940", "Tag A, 2.9\" BWR", "0033"),
        new("NEMR92129491", "Tag B, 2.1\" BWR", "410B"),
    ];

    /// <summary>The user's file: %APPDATA%\EPaperTags\tags.json (~/.config/EPaperTags on Linux).</summary>
    public static string DefaultPath => System.IO.Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "EPaperTags", FileName);

    /// <summary>
    /// Loads the user's file; on first use it is created from the <c>tags.json</c> next to the program, or from
    /// <see cref="BuiltIn"/> when there is none.
    /// </summary>
    public static TagRegistry LoadDefault()
    {
        string path = DefaultPath;
        if (!File.Exists(path))
        {
            Directory.CreateDirectory(System.IO.Path.GetDirectoryName(path)!);
            string shipped = System.IO.Path.Combine(AppContext.BaseDirectory, FileName);
            if (File.Exists(shipped))
            {
                File.Copy(shipped, path);
            }
            else
            {
                var fresh = new TagRegistry { Path = path };
                fresh._entries.AddRange(BuiltIn);
                fresh.Save();
            }
        }

        return Load(path);
    }

    public static TagRegistry Load(string path)
    {
        var registry = File.Exists(path) ? Parse(File.ReadAllText(path, Encoding.UTF8)) : new TagRegistry();
        registry.Path = path;
        return registry;
    }

    public static TagRegistry Parse(string json)
    {
        var registry = new TagRegistry();
        JsonDocument doc;
        try
        {
            doc = JsonDocument.Parse(json, new JsonDocumentOptions { AllowTrailingCommas = true, CommentHandling = JsonCommentHandling.Skip });
        }
        catch (JsonException ex)
        {
            throw new InvalidDataException($"The tag list has an error: {ex.Message}");
        }

        using (doc)
        {
            var root = doc.RootElement;
            if (root.ValueKind != JsonValueKind.Object)
            {
                throw new InvalidDataException("The tag list must be a JSON object.");
            }

            if (!root.TryGetProperty("tags", out var tags) && !root.TryGetProperty("etiquetas", out tags))
            {
                return registry;
            }

            if (tags.ValueKind != JsonValueKind.Object)
            {
                return registry;
            }

            foreach (var p in tags.EnumerateObject())
            {
                var o = p.Value;
                if (o.ValueKind != JsonValueKind.Object)
                {
                    continue;
                }

                registry.Set(new TagEntry(
                    p.Name,
                    Str(o, "description") ?? Str(o, "descricao"),
                    Str(o, "type") ?? Str(o, "tipo"),
                    Bool(o, "mirror") ?? Bool(o, "espelho"),
                    Str(o, "resolution") ?? Str(o, "resolucao"),
                    Int(o, "shift") ?? Int(o, "deslocar") ?? 0,
                    Bool(o, "invert") ?? Bool(o, "inverter") ?? false,
                    Str(o, "address")));
            }
        }

        return registry;
    }

    private static string? Str(JsonElement o, string name) =>
        o.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.String ? v.GetString() : null;

    private static bool? Bool(JsonElement o, string name) =>
        o.TryGetProperty(name, out var v) && v.ValueKind is JsonValueKind.True or JsonValueKind.False ? v.GetBoolean() : null;

    private static int? Int(JsonElement o, string name) =>
        o.TryGetProperty(name, out var v) && v.ValueKind == JsonValueKind.Number && v.TryGetInt32(out int i) ? i : null;

    public TagEntry? Find(string? name) =>
        name is null ? null : _entries.FirstOrDefault(e => string.Equals(e.Name, name, StringComparison.OrdinalIgnoreCase));

    public TagEntry? FindByAddress(ulong address) => _entries.FirstOrDefault(e => e.BluetoothAddress == address);

    /// <summary>Adds or replaces the entry with that name.</summary>
    public void Set(TagEntry entry)
    {
        int i = _entries.FindIndex(e => string.Equals(e.Name, entry.Name, StringComparison.OrdinalIgnoreCase));
        if (i >= 0)
        {
            _entries[i] = entry;
        }
        else
        {
            _entries.Add(entry);
        }
    }

    public bool Remove(string name) =>
        _entries.RemoveAll(e => string.Equals(e.Name, name, StringComparison.OrdinalIgnoreCase)) > 0;

    public string ToJson()
    {
        using var ms = new MemoryStream();
        using (var w = new Utf8JsonWriter(ms, new JsonWriterOptions { Indented = true, Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping }))
        {
            w.WriteStartObject();
            w.WriteStartObject("tags");
            foreach (var e in _entries)
            {
                w.WriteStartObject(e.Name);
                if (e.Description is not null)
                {
                    w.WriteString("description", e.Description);
                }

                if (e.Type is not null)
                {
                    w.WriteString("type", e.Type);
                }

                if (e.Mirror is bool m)
                {
                    w.WriteBoolean("mirror", m);
                }

                if (e.Resolution is not null)
                {
                    w.WriteString("resolution", e.Resolution);
                }

                if (e.Shift != 0)
                {
                    w.WriteNumber("shift", e.Shift);
                }

                if (e.Invert)
                {
                    w.WriteBoolean("invert", true);
                }

                if (e.Address is not null)
                {
                    w.WriteString("address", e.Address);
                }

                w.WriteEndObject();
            }

            w.WriteEndObject();
            w.WriteEndObject();
        }

        return Encoding.UTF8.GetString(ms.ToArray()).Replace("\r\n", "\n") + "\n";
    }

    public void Save(string? path = null)
    {
        path ??= Path ?? throw new InvalidOperationException("The tag list has no file to save to.");
        Directory.CreateDirectory(System.IO.Path.GetDirectoryName(System.IO.Path.GetFullPath(path))!);
        File.WriteAllText(path, ToJson(), new UTF8Encoding(false));
        Path = path;
    }

    // ---------------------------------------------------------------- profiles

    /// <summary>The type a scan saw: a PickSmart advertisement's code or a Poshiji advertisement's device number.</summary>
    public static TagType? AdvertisedType(TagAdvertisement? advertisement, XteAdvertisement? xte) =>
        xte is not null ? TagType.Xte(xte.DeviceNumber)
        : advertisement is not null ? TagType.PickSmart(advertisement.TypeCode)
        : null;

    /// <summary>
    /// The profile for a tag: the type from <paramref name="typeOverride"/>, else the entry, else the advertisement
    /// (<see cref="AdvertisedType"/>); then the resolution and mirror overrides (the options' first, then the entry's).
    /// A Poshiji device number outside the catalogue throws <see cref="NotSupportedException"/>.
    /// </summary>
    public static (TagProfile Profile, string Origin) ResolveProfile(
        TagEntry? entry,
        TagType? advertised,
        string? typeOverride = null,
        bool? mirrorOverride = null,
        (int Width, int Height)? scanSizeOverride = null)
    {
        TagType type;
        string source;
        if (typeOverride is not null)
        {
            type = TagType.Parse(typeOverride)
                   ?? throw new ArgumentException(
                       $"Not a type: \"{typeOverride}\". Write a PickSmart code in hexadecimal (0033, 410B) or a Poshiji model (PSJ-213).");
            source = "the options";
        }
        else if (entry?.ParsedType is TagType t)
        {
            type = t;
            source = "the tag list";
        }
        else if (advertised is TagType a)
        {
            type = a;
            source = "the Bluetooth advertisement";
        }
        else
        {
            throw new InvalidOperationException(
                "The tag's type is unknown: its advertisement does not carry it. Give the type (0033 for the 2.9\" tag, 410B " +
                "for the 2.1\" one, PSJ-213 for the Poshiji 2.13\") or add the tag to the tag list.");
        }

        var lookup = type.Lookup();
        var profile = lookup.Profile;
        var size = scanSizeOverride ?? ProfileCatalog.ParseSize(entry?.Resolution);
        if (size is { } s)
        {
            profile = profile.WithScanSize(s.Width, s.Height);
        }

        bool? mirror = mirrorOverride ?? entry?.Mirror;
        if (mirror is bool mx && mx != profile.MirrorX)
        {
            profile = profile with { MirrorX = mx, Name = $"{profile.Name}, mirror {(mx ? "on" : "off")}" };
        }

        return (profile, string.Create(CultureInfo.InvariantCulture, $"{type.Describe()} from {source}, {lookup.Origin}"));
    }
}
