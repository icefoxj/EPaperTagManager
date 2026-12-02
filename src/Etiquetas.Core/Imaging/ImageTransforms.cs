namespace Etiquetas.Core.Imaging;

/// <summary>
/// Rotações, espelhos e deslocamentos. Todas as operações devolvem uma imagem nova.
/// </summary>
public static class ImageTransforms
{
    /// <summary>
    /// Roda a imagem no sentido contrário ao dos ponteiros do relógio, em múltiplos de 90°.
    /// É o mesmo sentido do <c>Image.rotate(graus, expand=True)</c> do Pillow, que o
    /// hass-ble-esl usa nos perfis das etiquetas.
    /// </summary>
    public static RgbaImage RotateCounterClockwise(RgbaImage source, int degrees)
    {
        int w = source.Width;
        int h = source.Height;

        return NormalizeDegrees(degrees) switch
        {
            0 => source.Clone(),
            // O canto superior direito passa a ser o canto superior esquerdo.
            90 => Remap(source, h, w, (x, y) => (y, w - 1 - x)),
            180 => Remap(source, w, h, (x, y) => (w - 1 - x, h - 1 - y)),
            // 270° no sentido contrário = 90° no sentido dos ponteiros.
            270 => Remap(source, h, w, (x, y) => (h - 1 - y, x)),
            _ => throw new ArgumentException($"Só sei rodar em múltiplos de 90° (pediu {degrees}°).", nameof(degrees)),
        };
    }

    /// <summary>Espelho horizontal: a coluna da esquerda passa para a direita.</summary>
    public static RgbaImage MirrorHorizontal(RgbaImage source) =>
        Remap(source, source.Width, source.Height, (x, y) => (source.Width - 1 - x, y));

    /// <summary>Espelho vertical: a linha de cima passa para baixo.</summary>
    public static RgbaImage MirrorVertical(RgbaImage source) =>
        Remap(source, source.Width, source.Height, (x, y) => (x, source.Height - 1 - y));

    /// <summary>
    /// Move o conteúdo <paramref name="dx"/> pixels para a direita e <paramref name="dy"/>
    /// para baixo (valores negativos movem no sentido contrário). O espaço que fica vazio
    /// é pintado com <paramref name="fill"/>.
    /// </summary>
    public static RgbaImage Shift(RgbaImage source, int dx, int dy, Rgb fill)
    {
        var result = RgbaImage.Filled(source.Width, source.Height, fill);
        for (int y = 0; y < source.Height; y++)
        {
            int ty = y + dy;
            if (ty < 0 || ty >= source.Height)
            {
                continue;
            }

            for (int x = 0; x < source.Width; x++)
            {
                int tx = x + dx;
                if (tx >= 0 && tx < source.Width)
                {
                    result.SetPixel(tx, ty, source.GetPixel(x, y));
                }
            }
        }

        return result;
    }

    private static int NormalizeDegrees(int degrees) => ((degrees % 360) + 360) % 360;

    /// <summary>Copia cada pixel (x, y) da origem para a posição que a função indicar.</summary>
    private static RgbaImage Remap(RgbaImage source, int newWidth, int newHeight, Func<int, int, (int X, int Y)> destinationOf)
    {
        var result = new RgbaImage(newWidth, newHeight);
        for (int y = 0; y < source.Height; y++)
        {
            for (int x = 0; x < source.Width; x++)
            {
                var (dx, dy) = destinationOf(x, y);
                int from = (y * source.Width + x) * 4;
                int to = (dy * newWidth + dx) * 4;
                Array.Copy(source.Pixels, from, result.Pixels, to, 4);
            }
        }

        return result;
    }
}
