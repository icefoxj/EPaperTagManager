namespace Etiquetas.Core.Imaging;

/// <summary>Uma cor sem transparência.</summary>
public readonly record struct Rgb(byte R, byte G, byte B)
{
    public static readonly Rgb Black = new(0, 0, 0);
    public static readonly Rgb White = new(255, 255, 255);
    public static readonly Rgb Red = new(255, 0, 0);
}

/// <summary>
/// Imagem simples em memória: 4 bytes por pixel (R, G, B, A), guardados linha a linha,
/// da esquerda para a direita e de cima para baixo. É a mesma ordem do ImageData de um
/// canvas HTML, o que facilita comparar com o código do atc1441.
/// </summary>
public sealed class RgbaImage
{
    public int Width { get; }
    public int Height { get; }
    public byte[] Pixels { get; }

    public RgbaImage(int width, int height)
        : this(width, height, new byte[checked(width * height * 4)])
    {
    }

    public RgbaImage(int width, int height, byte[] pixels)
    {
        if (width <= 0 || height <= 0)
        {
            throw new ArgumentOutOfRangeException(nameof(width), "A largura e a altura têm de ser positivas.");
        }

        if (pixels.Length != width * height * 4)
        {
            throw new ArgumentException(
                $"Esperava {width * height * 4} bytes para {width}×{height}, mas recebi {pixels.Length}.",
                nameof(pixels));
        }

        Width = width;
        Height = height;
        Pixels = pixels;
    }

    /// <summary>Cria uma imagem toda de uma cor.</summary>
    public static RgbaImage Filled(int width, int height, Rgb color)
    {
        var image = new RgbaImage(width, height);
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                image.SetPixel(x, y, color);
            }
        }

        return image;
    }

    public Rgb GetPixel(int x, int y)
    {
        int i = IndexOf(x, y);
        return new Rgb(Pixels[i], Pixels[i + 1], Pixels[i + 2]);
    }

    public void SetPixel(int x, int y, Rgb color)
    {
        int i = IndexOf(x, y);
        Pixels[i] = color.R;
        Pixels[i + 1] = color.G;
        Pixels[i + 2] = color.B;
        Pixels[i + 3] = 255;
    }

    public RgbaImage Clone() => new(Width, Height, (byte[])Pixels.Clone());

    private int IndexOf(int x, int y)
    {
        if ((uint)x >= (uint)Width || (uint)y >= (uint)Height)
        {
            throw new ArgumentOutOfRangeException(nameof(x), $"O pixel ({x}, {y}) está fora da imagem {Width}×{Height}.");
        }

        return (y * Width + x) * 4;
    }
}
