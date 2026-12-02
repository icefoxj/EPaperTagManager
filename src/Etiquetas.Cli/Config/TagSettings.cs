using System.Text.Json;
using System.Text.Json.Serialization;
using Etiquetas.Core.Advertising;

namespace Etiquetas.Cli.Config;

/// <summary>Uma etiqueta no etiquetas.json.</summary>
public sealed class TagEntry
{
    [JsonPropertyName("tipo")]
    public string? Type { get; set; }

    [JsonPropertyName("resolucao")]
    public string? Resolution { get; set; }

    [JsonPropertyName("espelho")]
    public bool? Mirror { get; set; }

    [JsonPropertyName("descricao")]
    public string? Description { get; set; }
}

/// <summary>
/// O ficheiro etiquetas.json, ao lado do executável: associa o nome de cada etiqueta ao
/// tipo, para não ser preciso escrever --tipo sempre.
/// </summary>
public sealed class TagSettings
{
    public const string FileName = "etiquetas.json";

    public static string DefaultPath => Path.Combine(AppContext.BaseDirectory, FileName);

    [JsonPropertyName("etiquetas")]
    public Dictionary<string, TagEntry> Tags { get; set; } = [];

    /// <summary>Lê o ficheiro; se não existir, devolve uma configuração vazia.</summary>
    public static TagSettings Load(string path)
    {
        if (!File.Exists(path))
        {
            return new TagSettings();
        }

        var options = new JsonSerializerOptions
        {
            PropertyNameCaseInsensitive = true,
            ReadCommentHandling = JsonCommentHandling.Skip,
            AllowTrailingCommas = true,
        };

        try
        {
            var settings = JsonSerializer.Deserialize<TagSettings>(File.ReadAllText(path), options) ?? new TagSettings();
            // Os nomes das etiquetas comparam-se sem distinguir maiúsculas de minúsculas.
            settings.Tags = new Dictionary<string, TagEntry>(settings.Tags, StringComparer.OrdinalIgnoreCase);
            return settings;
        }
        catch (JsonException ex)
        {
            throw new InvalidDataException($"O ficheiro {path} tem um erro: {ex.Message}");
        }
    }

    public TagEntry? Find(string? name) =>
        name is not null && Tags.TryGetValue(name, out var entry) ? entry : null;

    /// <summary>Procura pelo endereço, usando a regra nome → endereço das etiquetas NEMR.</summary>
    public TagEntry? FindByAddress(ulong address) =>
        Tags.FirstOrDefault(pair => TagAddress.FromName(pair.Key) == address).Value;
}
