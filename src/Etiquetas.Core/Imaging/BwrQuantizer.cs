namespace Etiquetas.Core.Imaging;

/// <summary>
/// Reduz uma imagem a preto, branco e (se a etiqueta tiver) vermelho.
/// </summary>
public static class BwrQuantizer
{
    /// <summary>
    /// Mesmas regras que o <c>getPixelData</c> do atc1441: um pixel é "branco" quando a
    /// luminância passa de 128 e é "vermelho" quando R &gt; 170 e G &lt; 170.
    /// </summary>
    public static double Luminance(Rgb c) => 0.2126 * c.R + 0.7152 * c.G + 0.0722 * c.B;

    public static bool IsRed(Rgb c) => c.R > 170 && c.G < 170;

    /// <summary>
    /// Devolve uma imagem só com as cores puras que a etiqueta consegue mostrar.
    /// </summary>
    /// <param name="allowRed">Falso nas etiquetas só a preto e branco.</param>
    /// <param name="dither">
    /// Verdadeiro para usar Floyd-Steinberg nos tons de cinzento. O vermelho é sempre
    /// decidido por limiar, sem difusão de erro, para não espalhar pontos vermelhos pelos
    /// cinzentos (é a mesma ideia do modo "combined" do gicisky-tag).
    /// </param>
    public static RgbaImage Quantize(RgbaImage source, bool allowRed, bool dither)
    {
        int w = source.Width;
        int h = source.Height;
        var result = new RgbaImage(w, h);

        // Luminância de cada pixel em vírgula flutuante, para acumular o erro do dithering.
        var gray = new double[w * h];
        var red = new bool[w * h];
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                var c = source.GetPixel(x, y);
                gray[y * w + x] = Luminance(c);
                red[y * w + x] = allowRed && IsRed(c);
            }
        }

        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                int i = y * w + x;
                if (red[i])
                {
                    result.SetPixel(x, y, Rgb.Red);
                    continue;
                }

                bool white = gray[i] > 128;
                result.SetPixel(x, y, white ? Rgb.White : Rgb.Black);

                if (!dither)
                {
                    continue;
                }

                // Floyd-Steinberg: distribui o erro pelos vizinhos ainda não tratados.
                double error = gray[i] - (white ? 255 : 0);
                Spread(gray, red, w, h, x + 1, y, error * 7 / 16);
                Spread(gray, red, w, h, x - 1, y + 1, error * 3 / 16);
                Spread(gray, red, w, h, x, y + 1, error * 5 / 16);
                Spread(gray, red, w, h, x + 1, y + 1, error * 1 / 16);
            }
        }

        return result;
    }

    private static void Spread(double[] gray, bool[] red, int w, int h, int x, int y, double amount)
    {
        if (x < 0 || x >= w || y >= h)
        {
            return;
        }

        int i = y * w + x;
        if (!red[i])
        {
            gray[i] += amount;
        }
    }
}
