using EPaperTags.Core.Advertising;
using EPaperTags.Core.Codec;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using EPaperTags.Core.Protocol;
using EPaperTags.Core.Registry;
using EPaperTags.Core.Rendering;
using EPaperTags.Windows.Bluetooth;
using EPaperTags.Windows.Imaging;

namespace EPaperTags.Windows;

public enum SendStage
{
    Preparing,
    Scanning,
    Connecting,
    Sending,
    Closing,
    Done,
}

/// <summary>Where a send is; <see cref="Part"/> and <see cref="PartCount"/> while sending.</summary>
public sealed record SendProgress(SendStage Stage, string Message, int Part = 0, int PartCount = 0, bool IsResend = false);

/// <summary>Choices for one send; null keeps what the tag list and the profile say.</summary>
public sealed record SendOptions
{
    /// <summary>The type code (hexadecimal), when the tag list and the advertisement do not give it.</summary>
    public string? Type { get; init; }

    /// <summary>The Bluetooth address, when the name does not give it.</summary>
    public string? Address { get; init; }

    public bool? Mirror { get; init; }
    public (int Width, int Height)? ScanSize { get; init; }
    public int? Shift { get; init; }
    public bool? Invert { get; init; }

    /// <summary>The longest scan before connecting (Windows connects only to recently seen tags).</summary>
    public TimeSpan ScanTime { get; init; } = TimeSpan.FromSeconds(8);

    /// <summary>Send to a simulated tag instead (no Bluetooth).</summary>
    public bool Simulate { get; init; }

    /// <summary>Only draw and encode: no Bluetooth (the tag list or <see cref="Type"/> must give the type).</summary>
    public bool NoSend { get; init; }
}

/// <summary>The image ready for a tag: the profile, the drawing (after shift and invert) and the bytes to send.</summary>
public sealed record PreparedImage(TagProfile Profile, string ProfileOrigin, TagBitmap Drawing, byte[] Payload);

/// <summary>What a send did. <see cref="Closed"/>: whether Windows closed the link (the tag refreshes then).</summary>
public sealed record SendResult(PreparedImage Image, UploadResult? Upload, bool? Closed, FoundTag? Found, SimulatedTag? Simulated);

/// <summary>
/// Sends images to tags from Windows in one call (docs/library.md): finds the tag in the tag list and in a scan,
/// picks its profile, draws (a design, a bitmap or a picture), encodes, connects, uploads and waits for the link to
/// close.
/// </summary>
/// <example>
/// <code>
/// var client = new TagClient(TagRegistry.LoadDefault());
/// var design = DesignJson.Load("status.eptag");
/// await client.SendAsync("NEMR92943940", design, new Dictionary&lt;string, string&gt; { ["percent"] = "47" });
/// </code>
/// </example>
public sealed class TagClient(TagRegistry? registry = null, Action<string>? log = null)
{
    public TagRegistry Registry { get; } = registry ?? TagRegistry.LoadDefault();

    /// <summary>Decodes the pictures of image elements (WIC: PNG, JPEG, BMP, GIF, TIFF...).</summary>
    public IImageDecoder Decoder { get; set; } = WicImageDecoder.Instance;

    /// <summary>Gets every protocol packet in hexadecimal (verbose logging).</summary>
    public Action<string>? Log { get; set; } = log;

    public Task<ScanResult> ScanAsync(TimeSpan duration, CancellationToken cancellationToken = default, Action<FoundTag>? onFound = null) =>
        TagScanner.ScanAsync(duration, null, null, cancellationToken, onFound);

    /// <summary>Sends a design, filled with <paramref name="values"/>, scaled to the tag when its size differs.</summary>
    public Task<SendResult> SendAsync(string tag, Design design, IReadOnlyDictionary<string, string>? values = null,
        SendOptions? options = null, IProgress<SendProgress>? progress = null, CancellationToken cancellationToken = default) =>
        SendAsync(tag, profile => DesignRenderer.RenderForProfile(design, profile, values, Decoder, Log), options, progress,
            cancellationToken);

    /// <summary>Sends a bitmap drawn by the caller (at the top left of the tag's drawing).</summary>
    public Task<SendResult> SendAsync(string tag, TagBitmap bitmap, SendOptions? options = null,
        IProgress<SendProgress>? progress = null, CancellationToken cancellationToken = default) =>
        SendAsync(tag, profile =>
        {
            if (bitmap.Width == profile.Width && bitmap.Height == profile.Height)
            {
                return bitmap;
            }

            var canvas = new Canvas(profile);
            canvas.Blit(0, 0, bitmap);
            return canvas.Bitmap;
        }, options, progress, cancellationToken);

    /// <summary>Sends a picture file fitted to the visible area (the image card, docs/design.md §6.9).</summary>
    public Task<SendResult> SendImageAsync(string tag, byte[] imageFile, bool dither = true, SendOptions? options = null,
        IProgress<SendProgress>? progress = null, CancellationToken cancellationToken = default) =>
        SendAsync(tag, profile => DesignRenderer.RenderForProfile(QuickDesigns.Image(imageFile, profile, dither), profile, null,
            Decoder, Log), options, progress, cancellationToken);

    /// <summary>The general form: <paramref name="draw"/> makes the drawing for the tag's profile.</summary>
    public async Task<SendResult> SendAsync(string tag, Func<TagProfile, TagBitmap> draw, SendOptions? options = null,
        IProgress<SendProgress>? progress = null, CancellationToken cancellationToken = default)
    {
        options ??= new SendOptions();
        var (name, address, entry) = Identify(tag, options);
        bool forReal = !options.NoSend && !options.Simulate;
        bool typeKnown = options.Type is not null || entry?.TypeCode is not null;

        // 1. Scan: always before a real send (Windows connects only to tags it saw recently), and when the type has to
        //    come from the advertisement.
        FoundTag? found = null;
        if (forReal || !typeKnown)
        {
            progress?.Report(new SendProgress(SendStage.Scanning, $"Looking for {tag}..."));
            var scan = await TagScanner.ScanAsync(options.ScanTime,
                t => Matches(t, address, name) && (typeKnown || t.Advertisement is not null), address, cancellationToken);
            found = scan.Tags.FirstOrDefault(t => Matches(t, address, name));
            if (found is null && forReal)
            {
                if (address is ulong held && await WinRtTagTransport.IsConnectedAsync(held, cancellationToken))
                {
                    throw new TagProtocolException(
                        $"The tag {TagAddress.Format(held)} does not advertise because Windows still has a link open to it. " +
                        "Close the programs that were connected to the tag (for example atc1441's uploader in a browser), or turn " +
                        "Windows' Bluetooth off and on, and try again.");
                }

                throw new TagProtocolException(
                    $"The tag {tag} did not show up in {options.ScanTime.TotalSeconds:0} s. Bring it closer to the PC.");
            }

            if (found is not null)
            {
                address = found.Address;
                entry ??= Registry.Find(found.Name) ?? Registry.FindByAddress(found.Address);
            }
        }

        // 2. Profile and drawing.
        progress?.Report(new SendProgress(SendStage.Preparing, "Drawing the image..."));
        var (profile, origin) = TagRegistry.ResolveProfile(entry, found?.Advertisement, options.Type, options.Mirror, options.ScanSize);
        var image = Prepare(profile, origin, draw(profile), options.Shift ?? entry?.Shift ?? 0, options.Invert ?? entry?.Invert ?? false);
        Log?.Invoke($"Profile ({origin}): {profile}");
        if (options.NoSend)
        {
            progress?.Report(new SendProgress(SendStage.Done, "Image ready (not sent)."));
            return new SendResult(image, null, null, found, null);
        }

        var uploadProgress = new Relay<UploadProgress>(p => progress?.Report(new SendProgress(SendStage.Sending,
            $"Part {p.Part + 1}/{p.PartCount}{(p.IsResend ? " (resend)" : "")}", p.Part, p.PartCount, p.IsResend)));

        // 3a. Simulated tag.
        if (options.Simulate)
        {
            var simulated = new SimulatedTag();
            progress?.Report(new SendProgress(SendStage.Sending, "Sending to a simulated tag..."));
            var simResult = await new ImageUploader(simulated, log: Log).UploadAsync(image.Payload, uploadProgress, cancellationToken);
            progress?.Report(new SendProgress(SendStage.Done, "Sent to the simulated tag."));
            return new SendResult(image, simResult, null, found, simulated);
        }

        // 3b. The real tag, then wait for Windows to close the link: some tags refresh only then.
        ulong target = address ?? throw new TagProtocolException("The tag's Bluetooth address is unknown.");
        progress?.Report(new SendProgress(SendStage.Connecting, $"Connecting to {TagAddress.Format(target)}..."));
        var result = await UploadAsync(target, image.Payload, uploadProgress, cancellationToken);
        progress?.Report(new SendProgress(SendStage.Closing, "Closing the Bluetooth link..."));
        bool closed = await WinRtTagTransport.WaitForDisconnectAsync(target, cancellationToken);
        progress?.Report(new SendProgress(SendStage.Done, closed
            ? "Sent. The tag refreshes now (a BWR screen flickers for 15 to 30 s)."
            : "Sent, but Windows did not close the link within 18 s; the tag refreshes only when it closes."));
        return new SendResult(image, result, closed, found, null);
    }

    /// <summary>The drawing turned and shifted as the tag list asks, red removed on a black-and-white tag, encoded.</summary>
    public static PreparedImage Prepare(TagProfile profile, string origin, TagBitmap drawing, int shift = 0, bool invert = false)
    {
        if (drawing.Width != profile.Width || drawing.Height != profile.Height)
        {
            throw new ArgumentException($"The drawing is {drawing.Width}×{drawing.Height}; the tag needs {profile.Width}×{profile.Height}.");
        }

        if (invert)
        {
            drawing = drawing.Rotated180();
        }

        if (shift != 0)
        {
            drawing = drawing.ShiftedRows(shift);
        }

        if (!profile.HasSecondColor)
        {
            drawing = drawing.WithoutRed();
        }

        return new PreparedImage(profile, origin, drawing, ImageEncoder.EncodeDrawing(drawing, profile));
    }

    /// <summary>Connects, uploads and closes, in its own method so no reference to the Bluetooth objects survives it.</summary>
    private async Task<UploadResult> UploadAsync(ulong address, byte[] payload, IProgress<UploadProgress> progress, CancellationToken ct)
    {
        await using var transport = await WinRtTagTransport.ConnectAsync(address, Log, ct);
        return await new ImageUploader(transport, log: Log).UploadAsync(payload, progress, ct);
    }

    private (string? Name, ulong? Address, TagEntry? Entry) Identify(string tag, SendOptions options)
    {
        ulong? given = options.Address is null
            ? null
            : TagAddress.Parse(options.Address) ?? throw new ArgumentException($"Not an address: \"{options.Address}\" (use FF:FF:92:94:39:40).");
        if (!TagScanner.IsTagName(tag) && TagAddress.Parse(tag) is ulong asAddress)
        {
            var byAddress = Registry.FindByAddress(asAddress);
            return (byAddress?.Name, given ?? asAddress, byAddress);
        }

        var entry = Registry.Find(tag);
        return (tag, given ?? entry?.BluetoothAddress ?? TagAddress.FromName(tag), entry);
    }

    /// <summary>Passes reports on at once (Progress&lt;T&gt; would post them, out of order in a console).</summary>
    private sealed class Relay<T>(Action<T> action) : IProgress<T>
    {
        public void Report(T value) => action(value);
    }

    private static bool Matches(FoundTag t, ulong? address, string? name) =>
        (address is ulong a && t.Address == a) || (name is not null && string.Equals(t.Name, name, StringComparison.OrdinalIgnoreCase));
}
