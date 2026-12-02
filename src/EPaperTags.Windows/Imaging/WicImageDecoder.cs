using System.Runtime.InteropServices.WindowsRuntime;
using EPaperTags.Core.Imaging;
using Windows.Graphics.Imaging;
using Windows.Storage.Streams;

namespace EPaperTags.Windows.Imaging;

/// <summary>
/// Decodes pictures with Windows' imaging component (WIC through WinRT): PNG, JPEG, BMP, GIF (first frame), TIFF,
/// ICO, HEIF/WebP when their codecs are installed. EXIF orientation is applied; colours are not managed.
/// </summary>
public sealed class WicImageDecoder : IImageDecoder
{
    public static readonly WicImageDecoder Instance = new();

    public RgbaImage? Decode(byte[] file)
    {
        if (file.Length == 0)
        {
            return null;
        }

        // PNG goes through the core's decoder so that Windows and the C++ library read it identically.
        if (PngCodec.IsPng(file))
        {
            return PngCodec.Decode(file);
        }

        try
        {
            // On a pool thread: blocking on a WinRT operation from a UI thread must not wait for that thread.
            return Task.Run(() => DecodeAsync(file)).GetAwaiter().GetResult();
        }
        catch (Exception ex) when (ex is ArgumentException or InvalidCastException || ex.HResult == unchecked((int)0x88982F50))
        {
            return null; // WINCODEC_ERR_COMPONENTNOTFOUND: not an image WIC knows
        }
    }

    public static async Task<RgbaImage> DecodeAsync(byte[] file)
    {
        using var stream = new InMemoryRandomAccessStream();
        await stream.WriteAsync(file.AsBuffer());
        stream.Seek(0);
        var decoder = await BitmapDecoder.CreateAsync(stream);
        var pixels = await decoder.GetPixelDataAsync(
            BitmapPixelFormat.Rgba8,
            BitmapAlphaMode.Straight,
            new BitmapTransform(),
            ExifOrientationMode.RespectExifOrientation,
            ColorManagementMode.DoNotColorManage);
        // With the EXIF orientation applied, the pixels are OrientedPixelWidth x OrientedPixelHeight.
        return new RgbaImage((int)decoder.OrientedPixelWidth, (int)decoder.OrientedPixelHeight, pixels.DetachPixelData());
    }
}
