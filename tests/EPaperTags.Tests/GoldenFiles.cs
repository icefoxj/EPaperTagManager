using System.Text.Json;
using EPaperTags.Core.Imaging;

namespace EPaperTags.Tests;

/// <summary>A type decoded by the original decodeTypes (testdata/vectors/atc1441-types.json).</summary>
internal sealed record Atc1441Type(string Type, string Width, string Height, bool Mirror, bool SecondColor, bool Compression);

/// <summary>The files of testdata/, made by the original code of the sources (tools/vectors) or by tools/render.</summary>
internal static class GoldenFiles
{
    public static string Folder => Path.Combine(AppContext.BaseDirectory, "testdata");

    public static string Vectors => Path.Combine(Folder, "vectors");

    public static byte[] Read(string name) => File.ReadAllBytes(Path.Combine(Vectors, name));

    public static RgbaImage Image(string name, int width, int height) => new(width, height, Read(name));

    public static List<Atc1441Type> Atc1441Types() =>
        JsonSerializer.Deserialize<List<Atc1441Type>>(
            File.ReadAllText(Path.Combine(Vectors, "atc1441-types.json")),
            new JsonSerializerOptions { PropertyNameCaseInsensitive = true })!;

    /// <summary>Compares two arrays and, when they differ, says where the first difference is.</summary>
    public static void AssertSameBytes(byte[] expected, byte[] actual)
    {
        Assert.Equal(expected.Length, actual.Length);
        for (int i = 0; i < expected.Length; i++)
        {
            if (expected[i] != actual[i])
            {
                Assert.Fail($"The bytes differ at offset {i}: expected {expected[i]:X2}, got {actual[i]:X2}.");
            }
        }
    }
}
