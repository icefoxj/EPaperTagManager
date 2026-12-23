using System.Globalization;
using EPaperTags.Core.Codec;

namespace EPaperTags.Cli.Cli;

/// <summary>An error in the command-line arguments.</summary>
public sealed class OptionsException(string message) : Exception(message);

/// <summary>What to draw.</summary>
public enum Source
{
    None,
    Design,
    Image,
    Text,
    Test,
}

/// <summary>The parsed options.</summary>
public sealed record Options
{
    /// <summary>list, send or help.</summary>
    public required string Command { get; init; }

    public string? Tag { get; init; }
    public string? Address { get; init; }
    public string? Type { get; init; }
    public Source Source { get; init; }

    /// <summary>The design or image file, or the text lines.</summary>
    public string? Input { get; init; }

    public Dictionary<string, string> Values { get; init; } = [];
    public string? Preview { get; init; }

    /// <summary>Scan canvas size (width × height), from --resolution.</summary>
    public (int Width, int Height)? ScanSize { get; init; }

    /// <summary>null = automatic (the profile's).</summary>
    public bool? Mirror { get; init; }

    public int? Shift { get; init; }
    public bool? Invert { get; init; }
    public int ScanSeconds { get; init; } = 8;
    public bool Dither { get; init; }
    public bool NoSend { get; init; }
    public bool Simulate { get; init; }
    public bool Verbose { get; init; }
}

/// <summary>
/// A hand-written parser (no packages). English commands and options (docs/design.md §8), with the Portuguese ones of
/// the first console app (2026-12-02) still accepted.
/// </summary>
public static class CommandLine
{
    public static Options Parse(string[] args)
    {
        if (args.Length == 0)
        {
            return new Options { Command = "help" };
        }

        string first = args[0].ToLowerInvariant();
        (string command, Source source) = first switch
        {
            "-h" or "--help" or "/?" or "help" or "ajuda" => ("help", Source.None),
            "list" or "scan" or "listar" => ("list", Source.None),
            "send" => ("send", Source.None),
            "text" or "texto" => ("send", Source.Text),
            "image" or "imagem" => ("send", Source.Image),
            "design" => ("send", Source.Design),
            "test" or "teste" => ("send", Source.Test),
            _ => throw new OptionsException($"Unknown command: \"{args[0]}\"."),
        };

        var options = new Options { Command = command, Source = source };
        int i = 1;

        // "eptag text "L1|L2"", "eptag image photo.png", "eptag design card.eptag": the input may follow the command.
        if (source is Source.Text or Source.Image or Source.Design && i < args.Length && !args[i].StartsWith("--", StringComparison.Ordinal))
        {
            options = options with { Input = args[i++] };
        }

        for (; i < args.Length; i++)
        {
            string arg = args[i];
            options = arg.ToLowerInvariant() switch
            {
                "--tag" or "--name" or "--nome" => options with { Tag = Value(args, ref i) },
                "--address" or "--endereco" => options with { Address = Value(args, ref i) },
                "--type" or "--tipo" => options with { Type = Value(args, ref i) },
                "--design" => WithSource(options, Source.Design, Value(args, ref i)),
                "--image" or "--file" or "--arquivo" => WithSource(options, Source.Image, Value(args, ref i)),
                "--text" or "--lines" or "--linhas" => WithSource(options, Source.Text, Value(args, ref i)),
                "--test" => WithSource(options, Source.Test, null),
                "--set" => WithValue(options, Value(args, ref i)),
                "--preview" or "--previa" => options with { Preview = Value(args, ref i) },
                "--resolution" or "--resolucao" => options with { ScanSize = ParseSize(Value(args, ref i)) },
                "--mirror" or "--espelho" => options with { Mirror = ParseMirror(Value(args, ref i)) },
                "--shift" or "--deslocar" => options with { Shift = ParseInt(arg, Value(args, ref i)) },
                "--invert" or "--inverter" => options with { Invert = true },
                "--seconds" or "--segundos" => options with { ScanSeconds = ParsePositive(arg, Value(args, ref i)) },
                "--dither" => options with { Dither = true },
                "--no-send" or "--sem-enviar" => options with { NoSend = true },
                "--simulate" or "--simular" => options with { Simulate = true },
                "--verbose" or "-v" => options with { Verbose = true },
                _ => throw new OptionsException($"Unknown option: \"{arg}\"."),
            };
        }

        Validate(options);
        return options;
    }

    private static Options WithSource(Options o, Source source, string? input)
    {
        if (o.Source != Source.None && o.Source != source)
        {
            throw new OptionsException("Give one of --design, --image, --text or --test.");
        }

        return o with { Source = source, Input = input ?? o.Input };
    }

    private static Options WithValue(Options o, string pair)
    {
        int eq = pair.IndexOf('=');
        if (eq <= 0)
        {
            throw new OptionsException($"--set needs KEY=VALUE, not \"{pair}\".");
        }

        o.Values[pair[..eq]] = pair[(eq + 1)..];
        return o;
    }

    /// <summary>Accepts "0033", "0x0033" or "33" (a PickSmart code, always hexadecimal) or "PSJ-213" (a Poshiji model).</summary>
    public static TagType ParseType(string text) =>
        TagType.Parse(text)
        ?? throw new OptionsException(
            $"Not a type: \"{text}\". Write a PickSmart code in hexadecimal (0033, 410B) or a Poshiji model (PSJ-213).");

    /// <summary>Accepts "128x296" (also with X or ×).</summary>
    public static (int Width, int Height) ParseSize(string text) =>
        ProfileCatalog.ParseSize(text)
        ?? throw new OptionsException($"Not a size: \"{text}\". Write width x height, for example 128x296.");

    private static void Validate(Options o)
    {
        if (o.Command != "send")
        {
            return;
        }

        if (o.Type is not null)
        {
            ParseType(o.Type);
        }

        switch (o.Source)
        {
            case Source.None:
                throw new OptionsException("send needs what to draw: --design FILE, --image FILE, --text \"L1|!L2\" or --test.");
            case Source.Text when string.IsNullOrWhiteSpace(o.Input):
                throw new OptionsException("text needs the lines, for example --text \"Line 1|!Line 2\".");
            case Source.Image or Source.Design when string.IsNullOrWhiteSpace(o.Input):
                throw new OptionsException($"{o.Source.ToString().ToLowerInvariant()} needs a file.");
        }

        if (o.Values.Count > 0 && o.Source != Source.Design)
        {
            throw new OptionsException("--set fills in a design's placeholders: use it with --design.");
        }

        if (o.Tag is null && o.Address is null && !o.NoSend && !o.Simulate)
        {
            throw new OptionsException("Which tag? Give --tag NAME (for example --tag NEMR92943940) or --address.");
        }

        if (o.Simulate && o.NoSend)
        {
            throw new OptionsException("--simulate and --no-send cannot be used together.");
        }
    }

    private static string Value(string[] args, ref int i)
    {
        if (i + 1 >= args.Length)
        {
            throw new OptionsException($"{args[i]} needs a value.");
        }

        return args[++i];
    }

    private static bool? ParseMirror(string text) => text.ToLowerInvariant() switch
    {
        "auto" => null,
        "on" or "yes" or "true" or "sim" => true,
        "off" or "no" or "false" or "nao" or "não" => false,
        _ => throw new OptionsException($"Not a value for --mirror: \"{text}\". Use auto, on or off."),
    };

    private static int ParseInt(string option, string text) =>
        int.TryParse(text, CultureInfo.InvariantCulture, out int value)
            ? value
            : throw new OptionsException($"Not a number for {option}: \"{text}\".");

    private static int ParsePositive(string option, string text)
    {
        int value = ParseInt(option, text);
        return value > 0 ? value : throw new OptionsException($"{option} must be greater than zero.");
    }

    public const string Help = """
        eptag (ET-01): puts designs, pictures and text on Gicisky / PICKSMART and Poshiji (PSJ) e-paper tags over
        Bluetooth LE

        Commands:
          list                              scan and show name, address, RSSI, battery and type
          send --tag NAME WHAT [options]    draw and send; WHAT is one of:
               --design card.eptag [--set KEY=VALUE]...   a design (Tag Studio), placeholders filled in
               --image photo.png [--dither]               a picture, fitted to the tag
               --text "L1|!L2"                            text lines (| between lines, ! at the start = red)
               --test                                     a pattern to check rotation and mirroring
          text "L1|!L2" | image FILE | design FILE | test   short forms of send
          help                              this help

        Choosing the tag:
          --tag NEMR92943940                by the name it advertises (a Poshiji tag: 37391610591C)
          --address FF:FF:92:94:39:40       by address
          --seconds N                       longest Bluetooth scan (default 8)

        Profile and image (override the tag list, %APPDATA%\EPaperTags\tags.json):
          --type 0033 | PSJ-213             the tag's type: a PickSmart code in hexadecimal or a Poshiji model
                                            (when the tag list and the advertisement lack it)
          --resolution 128x296              the scan canvas (width x height, as in atc1441's uploader)
          --mirror auto|on|off              overrides the profile's mirror
          --invert                          turns the image 180°
          --shift N                         moves the image N rows down (negative: up)

        Output:
          --preview file.png                writes the image as the tag should show it
          --no-send                         only draws; no Bluetooth (needs the type from the list or --type)
          --simulate                        sends to a simulated tag and lists the packets
          --verbose                         shows every packet in hexadecimal

        Examples:
          eptag list
          eptag test --tag NEMR92943940 --preview test.png
          eptag text --tag NEMR92129491 --text "Hello|!SALE"
          eptag test --tag 37391610591C               a Poshiji PSJ-213
          eptag send --tag NEMR92943940 --design status.eptag --set percent=47 --set state=PRINTING
          eptag image photo.jpg --tag NEMR92943940 --dither

        The Portuguese commands of the first version still work (listar, texto --linhas, imagem --arquivo, teste,
        --nome, --endereco, --tipo, --espelho sim|nao, --resolucao, --deslocar, --inverter, --previa, --sem-enviar,
        --simular, --segundos).
        """;
}
