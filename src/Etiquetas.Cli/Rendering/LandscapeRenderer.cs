using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;
using System.Runtime.InteropServices;
using Etiquetas.Core.Imaging;

namespace Etiquetas.Cli.Rendering;

/// <summary>Uma linha de texto e a sua cor.</summary>
public sealed record TextLine(string Text, bool Red);

/// <summary>
/// Desenha com o System.Drawing (GDI+) a imagem deitada, tal como se vê na etiqueta.
/// Só as primeiras <c>visibleHeight</c> linhas são usadas para o conteúdo.
/// </summary>
public static class LandscapeRenderer
{
    private const int Margin = 4;

    private static readonly FontFamily Family = PickFamily();

    public static RgbaImage RenderText(int width, int height, int visibleHeight, IReadOnlyList<TextLine> lines)
    {
        using var bitmap = NewCanvas(width, height, out Graphics g);
        using (g)
        {
            var area = new RectangleF(Margin, Margin, width - 2 * Margin, visibleHeight - 2 * Margin);
            using var format = new StringFormat(StringFormat.GenericTypographic)
            {
                Alignment = StringAlignment.Center,
                FormatFlags = StringFormatFlags.NoWrap,
            };
            using var font = FitFont(g, lines, area.Size, format);

            float lineHeight = font.GetHeight(g);
            float y = area.Top + (area.Height - lineHeight * lines.Count) / 2;
            foreach (var line in lines)
            {
                using var brush = new SolidBrush(line.Red ? Color.Red : Color.Black);
                g.DrawString(line.Text, font, brush, new RectangleF(area.Left, y, area.Width, lineHeight), format);
                y += lineHeight;
            }
        }

        return ToRgba(bitmap);
    }

    /// <summary>Carrega uma imagem e redimensiona-a para caber, centrada, sem a deformar.</summary>
    public static RgbaImage RenderImage(int width, int height, int visibleHeight, string path)
    {
        if (!File.Exists(path))
        {
            throw new FileNotFoundException($"Não encontrei a imagem {Path.GetFullPath(path)}.", path);
        }

        using var stream = File.OpenRead(path);
        Image source;
        try
        {
            source = Image.FromStream(stream);
        }
        catch (ArgumentException)
        {
            throw new InvalidDataException($"O ficheiro {path} não é uma imagem que o Windows consiga abrir.");
        }

        using (source)
        using (var bitmap = NewCanvas(width, height, out Graphics g))
        {
            using (g)
            {
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;

                float scale = Math.Min((float)width / source.Width, (float)visibleHeight / source.Height);
                int w = Math.Max(1, (int)Math.Round(source.Width * scale));
                int h = Math.Max(1, (int)Math.Round(source.Height * scale));
                g.DrawImage(source, new Rectangle((width - w) / 2, (visibleHeight - h) / 2, w, h));
            }

            return ToRgba(bitmap);
        }
    }

    /// <summary>
    /// Padrão para acertar a orientação: moldura no limite do canvas, réguas de 8 em 8 px
    /// (traço longo de 32 em 32), "TOPO" no canto superior esquerdo, seta para cima e um
    /// bloco vermelho no canto inferior direito da área visível.
    /// </summary>
    public static RgbaImage RenderTestPattern(int width, int height, int visibleHeight, bool withRed)
    {
        using var bitmap = NewCanvas(width, height, out Graphics g);
        using (g)
        {
            using var pen = new Pen(Color.Black, 1);

            // Se um lado da moldura não aparecer, as linhas desse lado estão fora do ecrã.
            g.DrawRectangle(pen, 0, 0, width - 1, height - 1);
            for (int x = 0; x < width; x += 8)
            {
                int length = x % 32 == 0 ? 8 : 4;
                g.DrawLine(pen, x, 0, x, length);
                g.DrawLine(pen, x, height - 1, x, height - 1 - length);
            }

            for (int y = 0; y < height; y += 8)
            {
                int length = y % 32 == 0 ? 8 : 4;
                g.DrawLine(pen, 0, y, length, y);
                g.DrawLine(pen, width - 1, y, width - 1 - length, y);
            }

            // Limite da área visível, quando é menor do que o canvas.
            if (visibleHeight < height)
            {
                using var dashed = new Pen(Color.Black, 1) { DashStyle = DashStyle.Dash };
                g.DrawLine(dashed, 0, visibleHeight - 1, width - 1, visibleHeight - 1);
            }

            using var big = new Font(Family, 22, FontStyle.Bold, GraphicsUnit.Pixel);
            g.DrawString("TOPO", big, Brushes.Black, 12, 10);

            int cx = width / 2;
            int top = 12;
            int bottom = visibleHeight - 12;
            using var thick = new Pen(Color.Black, 4);
            g.DrawLine(thick, cx, top + 16, cx, bottom);
            g.FillPolygon(Brushes.Black, [new Point(cx, top), new Point(cx - 12, top + 18), new Point(cx + 12, top + 18)]);

            g.FillRectangle(withRed ? Brushes.Red : Brushes.Black, width - 12 - 48, visibleHeight - 12 - 28, 48, 28);

            using var small = new Font(Family, 12, FontStyle.Regular, GraphicsUnit.Pixel);
            g.DrawString($"{width}x{height}", small, Brushes.Black, 12, visibleHeight - 28);
        }

        return ToRgba(bitmap);
    }

    /// <summary>Grava a imagem em PNG (para a opção --previa).</summary>
    public static void SavePng(RgbaImage image, string path)
    {
        string? folder = Path.GetDirectoryName(Path.GetFullPath(path));
        if (folder is not null)
        {
            Directory.CreateDirectory(folder);
        }

        using var bitmap = new Bitmap(image.Width, image.Height, PixelFormat.Format32bppArgb);
        var data = bitmap.LockBits(new Rectangle(0, 0, image.Width, image.Height), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
        try
        {
            var row = new byte[image.Width * 4];
            for (int y = 0; y < image.Height; y++)
            {
                for (int x = 0; x < image.Width; x++)
                {
                    // O GDI+ guarda os pixels pela ordem B, G, R, A.
                    int from = (y * image.Width + x) * 4;
                    row[x * 4] = image.Pixels[from + 2];
                    row[x * 4 + 1] = image.Pixels[from + 1];
                    row[x * 4 + 2] = image.Pixels[from];
                    row[x * 4 + 3] = image.Pixels[from + 3];
                }

                Marshal.Copy(row, 0, data.Scan0 + y * data.Stride, row.Length);
            }
        }
        finally
        {
            bitmap.UnlockBits(data);
        }

        bitmap.Save(path, ImageFormat.Png);
    }

    private static Bitmap NewCanvas(int width, int height, out Graphics graphics)
    {
        var bitmap = new Bitmap(width, height, PixelFormat.Format32bppArgb);
        graphics = Graphics.FromImage(bitmap);
        graphics.Clear(Color.White);
        // Sem antialiasing: o ecrã só tem cores puras, e os cinzentos estragariam as letras.
        graphics.TextRenderingHint = TextRenderingHint.SingleBitPerPixelGridFit;
        graphics.SmoothingMode = SmoothingMode.None;
        return bitmap;
    }

    /// <summary>Procura o maior tamanho de letra em que todas as linhas cabem na área.</summary>
    private static Font FitFont(Graphics g, IReadOnlyList<TextLine> lines, SizeF area, StringFormat format)
    {
        for (float size = area.Height; size > 6; size--)
        {
            var font = new Font(Family, size, FontStyle.Bold, GraphicsUnit.Pixel);
            bool fits = font.GetHeight(g) * lines.Count <= area.Height
                && lines.All(line => g.MeasureString(line.Text, font, PointF.Empty, format).Width <= area.Width);
            if (fits)
            {
                return font;
            }

            font.Dispose();
        }

        return new Font(Family, 6, FontStyle.Bold, GraphicsUnit.Pixel);
    }

    private static FontFamily PickFamily()
    {
        try
        {
            return new FontFamily("Segoe UI");
        }
        catch (ArgumentException)
        {
            return FontFamily.GenericSansSerif;
        }
    }

    private static RgbaImage ToRgba(Bitmap bitmap)
    {
        var image = new RgbaImage(bitmap.Width, bitmap.Height);
        var data = bitmap.LockBits(new Rectangle(0, 0, bitmap.Width, bitmap.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        try
        {
            var row = new byte[bitmap.Width * 4];
            for (int y = 0; y < bitmap.Height; y++)
            {
                Marshal.Copy(data.Scan0 + y * data.Stride, row, 0, row.Length);
                for (int x = 0; x < bitmap.Width; x++)
                {
                    int to = (y * bitmap.Width + x) * 4;
                    image.Pixels[to] = row[x * 4 + 2];
                    image.Pixels[to + 1] = row[x * 4 + 1];
                    image.Pixels[to + 2] = row[x * 4];
                    image.Pixels[to + 3] = row[x * 4 + 3];
                }
            }
        }
        finally
        {
            bitmap.UnlockBits(data);
        }

        return image;
    }
}
