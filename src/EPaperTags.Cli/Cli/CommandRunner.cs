using EPaperTags.Core.Advertising;
using EPaperTags.Core.Codec;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using EPaperTags.Core.Protocol;
using EPaperTags.Core.Registry;
using EPaperTags.Core.Rendering;
using EPaperTags.Windows;
using EPaperTags.Windows.Bluetooth;

namespace EPaperTags.Cli.Cli;

/// <summary>Runs the list and send commands with <see cref="TagClient"/>.</summary>
public sealed class CommandRunner(Options options, TextWriter output)
{
    private readonly TagRegistry _registry = TagRegistry.LoadDefault();

    public Task<int> RunAsync(CancellationToken cancellationToken) => options.Command switch
    {
        "list" => ListAsync(cancellationToken),
        "send" => SendAsync(cancellationToken),
        _ => Task.FromResult(ShowHelp()),
    };

    private int ShowHelp()
    {
        output.WriteLine(CommandLine.Help);
        return 0;
    }

    // ------------------------------------------------------------------ list

    private async Task<int> ListAsync(CancellationToken cancellationToken)
    {
        output.WriteLine($"Scanning for tags for {options.ScanSeconds} s...");
        var (tags, devicesSeen) = await TagScanner.ScanAsync(TimeSpan.FromSeconds(options.ScanSeconds), null, null, cancellationToken);
        if (tags.Count == 0)
        {
            output.WriteLine(devicesSeen == 0
                ? "No Bluetooth advertisement received. Check that Bluetooth is on."
                : $"Saw {devicesSeen} Bluetooth devices, but none looks like a tag. Bring the tags closer to the PC.");
            return 1;
        }

        output.WriteLine();
        output.WriteLine($"{"Name",-14} {"Address",-17} {"RSSI",5} {"Battery",8}  {"Type",-7} Profile");
        foreach (var tag in tags)
        {
            output.WriteLine(
                $"{tag.Name ?? "(no name)",-14} {TagAddress.Format(tag.Address),-17} {tag.Rssi,5} {tag.BatteryText,8}  {tag.TypeText,-7} {DescribeProfile(tag)}");
        }

        if (tags.Any(tag => tag.AdvertisedType is null))
        {
            output.WriteLine();
            output.WriteLine("— = the tag did not advertise its type (manufacturer data 0x5053 or 0x5258). Give it with --type or in " +
                             $"{TagRegistry.DefaultPath}.");
        }

        return 0;
    }

    private string DescribeProfile(FoundTag tag)
    {
        try
        {
            var entry = _registry.Find(tag.Name) ?? _registry.FindByAddress(tag.Address);
            if (entry?.ParsedType is null && tag.AdvertisedType is null)
            {
                return "unknown";
            }

            var (profile, origin) = TagRegistry.ResolveProfile(entry, tag.AdvertisedType);
            return $"{profile.Name} ({origin})";
        }
        catch (Exception ex) when (ex is NotSupportedException or InvalidOperationException or ArgumentException)
        {
            return ex.Message;
        }
    }

    // ------------------------------------------------------------------ send

    private async Task<int> SendAsync(CancellationToken cancellationToken)
    {
        var sendOptions = new SendOptions
        {
            Type = options.Type,
            Address = options.Address,
            Mirror = options.Mirror,
            ScanSize = options.ScanSize,
            Shift = options.Shift,
            Invert = options.Invert,
            ScanTime = TimeSpan.FromSeconds(options.ScanSeconds),
            Simulate = options.Simulate,
            NoSend = options.NoSend,
        };
        var client = new TagClient(_registry, options.Verbose ? output.WriteLine : null);
        Func<TagProfile, TagBitmap> draw = Drawer(client);
        string tag = options.Tag ?? options.Address ?? "";
        if (tag.Length == 0)
        {
            // --no-send or --simulate without a tag: the type must come from --type.
            if (options.Type is null)
            {
                throw new OptionsException("Without a tag, give its type with --type (for example --type 0033 or --type PSJ-213).");
            }

            tag = "(none)";
        }

        var progress = new ConsoleProgress(output, !options.Verbose);
        var result = await client.SendAsync(tag, draw, sendOptions, progress, cancellationToken);
        progress.Finish();

        var image = result.Image;
        output.WriteLine($"Profile ({image.ProfileOrigin}): {image.Profile}");
        output.WriteLine($"Encoded image: {image.Payload.Length} bytes.");
        if (options.Preview is { } previewPath)
        {
            PngCodec.Save(image.Drawing.ToRgba(), previewPath);
            output.WriteLine($"Preview written to {Path.GetFullPath(previewPath)}.");
        }

        if (result.Upload is { } upload)
        {
            output.WriteLine(image.Profile.Protocol == TagProtocol.Xte
                ? $"Sent: {upload.PartCount} blocks of up to {upload.PartSize} bytes, {upload.Elapsed.TotalSeconds:0.0} s."
                : $"Sent: {upload.PartCount} parts of up to {upload.PartSize} bytes, {upload.Resends} resends, {upload.Elapsed.TotalSeconds:0.0} s.");
        }

        if (options.NoSend)
        {
            output.WriteLine("Nothing sent (--no-send).");
        }
        else if (result.Simulated is { } simulated)
        {
            PrintSimulation(simulated, image.Payload);
        }
        else if (result.Closed == true)
        {
            output.WriteLine(image.Profile.Protocol == TagProtocol.Xte
                ? "Link closed. The tag refreshes now."
                : "Link closed. The tag refreshes now (a BWR screen flickers for 15 to 30 s).");
        }
        else if (result.Closed == false && image.Profile.Protocol == TagProtocol.Xte)
        {
            output.WriteLine("Note: after 18 s Windows has not closed the link yet. A Poshiji tag refreshes without waiting for it.");
        }
        else if (result.Closed == false)
        {
            output.WriteLine(
                "Note: after 18 s Windows has not closed the link yet, and the tag refreshes only when it does. If the screen does " +
                "not change within a minute, close the other programs that were connected to the tag (for example atc1441's " +
                "uploader in a browser) or turn Windows' Bluetooth off and on.");
        }

        return 0;
    }

    private Func<TagProfile, TagBitmap> Drawer(TagClient client)
    {
        switch (options.Source)
        {
            case Source.Design:
            {
                var design = DesignJson.Load(options.Input!);
                foreach (string w in design.Warnings)
                {
                    output.WriteLine($"Warning: {w}");
                }

                var missing = design.PlaceholderKeys().Where(k => !options.Values.ContainsKey(k) && !design.Values.ContainsKey(k)).ToList();
                if (missing.Count > 0)
                {
                    output.WriteLine($"Note: no value for {string.Join(", ", missing.Select(k => "{" + k + "}"))}.");
                }

                return p => DesignRenderer.RenderForProfile(design, p, options.Values, client.Decoder, output.WriteLine);
            }

            case Source.Image:
            {
                byte[] file = File.ReadAllBytes(options.Input!);
                return p => DesignRenderer.RenderForProfile(QuickDesigns.Image(file, p, options.Dither), p, null, client.Decoder,
                    output.WriteLine);
            }

            case Source.Text:
                return p =>
                {
                    if (!p.HasRed && options.Input!.Split('|').Any(l => l.StartsWith('!')))
                    {
                        output.WriteLine($"Note: this tag has no red; the lines with ! are {(p.HasYellow ? "yellow" : "black")}.");
                    }

                    return DesignRenderer.RenderForProfile(QuickDesigns.Text(options.Input!, p), p);
                };

            default:
                return p => DesignRenderer.RenderForProfile(QuickDesigns.TestPattern(p), p);
        }
    }

    /// <summary>Lists the sequence written to the simulated tag.</summary>
    private void PrintSimulation(ITagTransport tag, byte[] payload)
    {
        // A Poshiji tag gets its frames in pieces: list the frames it rebuilt.
        var (written, received) = tag switch
        {
            SimulatedXteTag xte => (xte.Frames.Select(f => new WrittenPacket("XTE", f)).ToList(), xte.Received),
            SimulatedTag pickSmart => (pickSmart.Written.ToList(), pickSmart.Received),
            _ => ([], null),
        };

        if (!options.Verbose)
        {
            output.WriteLine();
            output.WriteLine("Sequence written to the simulated tag:");
            foreach (var packet in written)
            {
                string bytes = packet.Data.Length <= 12
                    ? Packets.ToHex(packet.Data)
                    : $"{Packets.ToHex(packet.Data.AsSpan(0, 12))} ... ({packet.Data.Length} bytes)";
                output.WriteLine($"  {packet.Target}  {bytes}");
            }
        }

        bool same = received is not null && received.AsSpan().SequenceEqual(payload);
        output.WriteLine(same
            ? $"The simulated tag received the right {payload.Length} bytes."
            : "Note: the simulated tag received different data from what was sent.");
    }

    /// <summary>Shows the stages, and "Part 12/40" on one line (every 10 parts when the output is redirected).</summary>
    private sealed class ConsoleProgress(TextWriter output, bool enabled) : IProgress<SendProgress>
    {
        private bool _inLine;

        public void Report(SendProgress value)
        {
            if (value.Stage != SendStage.Sending || value.PartCount == 0)
            {
                Finish();
                output.WriteLine(value.Message);
                return;
            }

            if (!enabled)
            {
                return;
            }

            if (Console.IsOutputRedirected)
            {
                if (value.Part % 10 == 0 || value.Part + 1 == value.PartCount)
                {
                    output.WriteLine(value.Message);
                }
            }
            else
            {
                output.Write($"\r{value.Message,-32}");
                _inLine = true;
            }
        }

        public void Finish()
        {
            if (_inLine)
            {
                output.WriteLine();
                _inLine = false;
            }
        }
    }
}
