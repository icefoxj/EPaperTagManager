using System.Text.Json;
using Etiquetas.Core.Imaging;

namespace Etiquetas.Tests;

/// <summary>Um tipo descodificado pelo decodeTypes original (Vetores/atc1441-tipos.json).</summary>
internal sealed record Atc1441Type(string Tipo, string Largura, string Altura, bool Espelho, bool SegundaCor, bool Compressao);

/// <summary>Acesso aos ficheiros da pasta Vetores, gerados pelo código original das fontes.</summary>
internal static class GoldenFiles
{
    private static string Folder => Path.Combine(AppContext.BaseDirectory, "Vetores");

    public static byte[] Read(string name) => File.ReadAllBytes(Path.Combine(Folder, name));

    public static RgbaImage Image(string name, int width, int height) => new(width, height, Read(name));

    public static List<Atc1441Type> Atc1441Types() =>
        JsonSerializer.Deserialize<List<Atc1441Type>>(
            File.ReadAllText(Path.Combine(Folder, "atc1441-tipos.json")),
            new JsonSerializerOptions { PropertyNameCaseInsensitive = true })!;

    /// <summary>Compara dois arrays e, se forem diferentes, diz onde está a primeira diferença.</summary>
    public static void AssertSameBytes(byte[] expected, byte[] actual)
    {
        Assert.Equal(expected.Length, actual.Length);
        for (int i = 0; i < expected.Length; i++)
        {
            if (expected[i] != actual[i])
            {
                Assert.Fail($"Os bytes diferem na posição {i}: esperado {expected[i]:X2}, obtido {actual[i]:X2}.");
            }
        }
    }
}
