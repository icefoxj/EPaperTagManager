using Etiquetas.Core.Imaging;

namespace Etiquetas.Tests;

public class ImageTransformsTests
{
    // Imagem 3×2 com um valor diferente em cada pixel (guardado no vermelho):
    //   10 20 30
    //   40 50 60
    private static RgbaImage Sample()
    {
        var image = new RgbaImage(3, 2);
        byte value = 0;
        for (int y = 0; y < 2; y++)
        {
            for (int x = 0; x < 3; x++)
            {
                value += 10;
                image.SetPixel(x, y, new Rgb(value, 0, 0));
            }
        }

        return image;
    }

    private static int[][] Values(RgbaImage image) =>
        Enumerable.Range(0, image.Height)
            .Select(y => Enumerable.Range(0, image.Width).Select(x => (int)image.GetPixel(x, y).R).ToArray())
            .ToArray();

    [Fact]
    public void Rotates90CounterClockwise()
    {
        var rotated = ImageTransforms.RotateCounterClockwise(Sample(), 90);

        Assert.Equal([[30, 60], [20, 50], [10, 40]], Values(rotated));
    }

    [Fact]
    public void Rotates270CounterClockwise()
    {
        var rotated = ImageTransforms.RotateCounterClockwise(Sample(), 270);

        Assert.Equal([[40, 10], [50, 20], [60, 30]], Values(rotated));
    }

    [Fact]
    public void Rotates180()
    {
        var rotated = ImageTransforms.RotateCounterClockwise(Sample(), 180);

        Assert.Equal([[60, 50, 40], [30, 20, 10]], Values(rotated));
    }

    [Fact]
    public void FourQuarterTurnsGiveTheSameImage()
    {
        var image = Sample();
        for (int i = 0; i < 4; i++)
        {
            image = ImageTransforms.RotateCounterClockwise(image, 90);
        }

        Assert.Equal(Values(Sample()), Values(image));
    }

    [Fact]
    public void MirrorsHorizontally()
    {
        Assert.Equal([[30, 20, 10], [60, 50, 40]], Values(ImageTransforms.MirrorHorizontal(Sample())));
    }

    [Fact]
    public void MirrorsVertically()
    {
        Assert.Equal([[40, 50, 60], [10, 20, 30]], Values(ImageTransforms.MirrorVertical(Sample())));
    }

    [Fact]
    public void ShiftMovesTheContentAndFillsTheGap()
    {
        var shifted = ImageTransforms.Shift(Sample(), 0, 1, new Rgb(99, 0, 0));

        Assert.Equal([[99, 99, 99], [10, 20, 30]], Values(shifted));
    }
}

public class BwrQuantizerTests
{
    [Fact]
    public void ThresholdsMatchTheAtc1441Rules()
    {
        var image = new RgbaImage(4, 1);
        image.SetPixel(0, 0, new Rgb(128, 128, 128)); // luminância 128: preto
        image.SetPixel(1, 0, new Rgb(129, 129, 129)); // luminância 129: branco
        image.SetPixel(2, 0, new Rgb(200, 100, 100)); // R > 170 e G < 170: vermelho
        image.SetPixel(3, 0, new Rgb(170, 100, 100)); // R = 170: não é vermelho

        var result = BwrQuantizer.Quantize(image, allowRed: true, dither: false);

        Assert.Equal(Rgb.Black, result.GetPixel(0, 0));
        Assert.Equal(Rgb.White, result.GetPixel(1, 0));
        Assert.Equal(Rgb.Red, result.GetPixel(2, 0));
        Assert.Equal(Rgb.Black, result.GetPixel(3, 0));
    }

    [Fact]
    public void WithoutRedTheRedPixelsFollowTheirLuminance()
    {
        var image = RgbaImage.Filled(1, 1, Rgb.Red);

        var result = BwrQuantizer.Quantize(image, allowRed: false, dither: false);

        Assert.Equal(Rgb.Black, result.GetPixel(0, 0));
    }

    [Fact]
    public void DitheringTurnsMidGrayIntoAMixOfBlackAndWhite()
    {
        var image = RgbaImage.Filled(16, 16, new Rgb(128, 128, 128));

        var result = BwrQuantizer.Quantize(image, allowRed: true, dither: true);

        int white = 0;
        for (int y = 0; y < 16; y++)
        {
            for (int x = 0; x < 16; x++)
            {
                var c = result.GetPixel(x, y);
                Assert.NotEqual(Rgb.Red, c);
                white += c == Rgb.White ? 1 : 0;
            }
        }

        // Cerca de metade dos pixels a branco.
        Assert.InRange(white, 96, 160);
    }
}
