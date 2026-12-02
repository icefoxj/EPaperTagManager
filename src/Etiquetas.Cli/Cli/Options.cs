using System.Globalization;

namespace Etiquetas.Cli.Cli;

/// <summary>Erro nos argumentos da linha de comando.</summary>
public sealed class OptionsException(string message) : Exception(message);

/// <summary>As opções já interpretadas.</summary>
public sealed record Options
{
    public required string Command { get; init; }
    public string? Name { get; init; }
    public string? Address { get; init; }
    public string? Type { get; init; }
    public string? Lines { get; init; }
    public string? File { get; init; }
    public string? Preview { get; init; }

    /// <summary>Tamanho do canvas de varrimento (largura × altura), de --resolucao.</summary>
    public (int Width, int Height)? ScanSize { get; init; }

    /// <summary>null = automático (o do perfil).</summary>
    public bool? Mirror { get; init; }

    public int Shift { get; init; }
    public int ScanSeconds { get; init; } = 8;
    public bool Dither { get; init; }
    public bool Invert { get; init; }
    public bool NoSend { get; init; }
    public bool Simulate { get; init; }
    public bool Verbose { get; init; }
}

/// <summary>Parser simples, escrito à mão, para não depender de pacotes extra.</summary>
public static class CommandLine
{
    private static readonly string[] Commands = ["listar", "texto", "imagem", "teste", "ajuda"];

    public static Options Parse(string[] args)
    {
        if (args.Length == 0)
        {
            return new Options { Command = "ajuda" };
        }

        string command = args[0].ToLowerInvariant();
        if (command is "-h" or "--help" or "/?")
        {
            command = "ajuda";
        }

        if (!Commands.Contains(command))
        {
            throw new OptionsException($"Comando desconhecido: \"{args[0]}\".");
        }

        var options = new Options { Command = command };
        for (int i = 1; i < args.Length; i++)
        {
            string arg = args[i];
            options = arg.ToLowerInvariant() switch
            {
                "--nome" => options with { Name = Value(args, ref i) },
                "--endereco" => options with { Address = Value(args, ref i) },
                "--tipo" => options with { Type = Value(args, ref i) },
                "--linhas" => options with { Lines = Value(args, ref i) },
                "--arquivo" => options with { File = Value(args, ref i) },
                "--previa" => options with { Preview = Value(args, ref i) },
                "--resolucao" => options with { ScanSize = ParseSize(Value(args, ref i)) },
                "--espelho" => options with { Mirror = ParseMirror(Value(args, ref i)) },
                "--deslocar" => options with { Shift = ParseInt(arg, Value(args, ref i)) },
                "--segundos" => options with { ScanSeconds = ParsePositive(arg, Value(args, ref i)) },
                "--dither" => options with { Dither = true },
                "--inverter" => options with { Invert = true },
                "--sem-enviar" => options with { NoSend = true },
                "--simular" => options with { Simulate = true },
                "--verbose" or "-v" => options with { Verbose = true },
                _ => throw new OptionsException($"Opção desconhecida: \"{arg}\"."),
            };
        }

        Validate(options);
        return options;
    }

    /// <summary>Aceita "0033", "0x0033" ou "33" (sempre em hexadecimal).</summary>
    public static ushort ParseType(string text)
    {
        string hex = text.Trim();
        if (hex.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
        {
            hex = hex[2..];
        }

        return ushort.TryParse(hex, NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out ushort type)
            ? type
            : throw new OptionsException($"Tipo inválido: \"{text}\". Escreva-o em hexadecimal, por exemplo 0033 ou 410B.");
    }

    /// <summary>Aceita "128x296" (também com X ou ×).</summary>
    public static (int Width, int Height) ParseSize(string text)
    {
        string[] parts = text.ToLowerInvariant().Split('x', '×');
        if (parts.Length == 2
            && int.TryParse(parts[0], CultureInfo.InvariantCulture, out int width) && width > 0
            && int.TryParse(parts[1], CultureInfo.InvariantCulture, out int height) && height > 0)
        {
            return (width, height);
        }

        throw new OptionsException($"Resolução inválida: \"{text}\". Use largura x altura, por exemplo 128x296.");
    }

    private static void Validate(Options options)
    {
        if (options.Command == "texto" && string.IsNullOrWhiteSpace(options.Lines))
        {
            throw new OptionsException("O comando texto precisa de --linhas, por exemplo --linhas \"Linha 1|!Linha 2\".");
        }

        if (options.Command == "imagem" && string.IsNullOrWhiteSpace(options.File))
        {
            throw new OptionsException("O comando imagem precisa de --arquivo, por exemplo --arquivo foto.png.");
        }

        if (options.Name is not null && options.Address is not null)
        {
            throw new OptionsException("Use --nome ou --endereco, não os dois.");
        }

        if (options.Simulate && options.NoSend)
        {
            throw new OptionsException("--simular e --sem-enviar não podem ser usados juntos.");
        }
    }

    private static string Value(string[] args, ref int i)
    {
        if (i + 1 >= args.Length)
        {
            throw new OptionsException($"Falta o valor de {args[i]}.");
        }

        return args[++i];
    }

    private static bool? ParseMirror(string text) => text.ToLowerInvariant() switch
    {
        "auto" => null,
        "sim" => true,
        "nao" or "não" => false,
        _ => throw new OptionsException($"Valor inválido para --espelho: \"{text}\". Use auto, sim ou nao."),
    };

    private static int ParseInt(string option, string text) =>
        int.TryParse(text, CultureInfo.InvariantCulture, out int value)
            ? value
            : throw new OptionsException($"Valor inválido para {option}: \"{text}\".");

    private static int ParsePositive(string option, string text)
    {
        int value = ParseInt(option, text);
        return value > 0 ? value : throw new OptionsException($"{option} tem de ser maior do que zero.");
    }

    public const string Help = """
        etiquetas: escreve texto e imagens em etiquetas e-paper Gicisky/Picksmart por Bluetooth LE

        Comandos:
          listar                       procura etiquetas e mostra nome, endereço, RSSI, bateria e tipo
          texto --linhas "L1|!L2"      escreve texto (| separa linhas, ! no início põe a linha a vermelho)
          imagem --arquivo foto.png    envia uma imagem, redimensionada para caber
          teste                        envia um padrão para confirmar a rotação e o espelho
          ajuda                        mostra esta ajuda

        Escolher a etiqueta:
          --nome NEMR92943940          pelo nome que anuncia por Bluetooth
          --endereco FF:FF:92:94:39:40 pelo endereço
          --segundos N                 tempo máximo de procura Bluetooth (por omissão 8)

        Perfil e imagem:
          --tipo 0033                  tipo da etiqueta em hexadecimal (quando não vem no anúncio)
          --resolucao 128x296          tamanho do canvas (largura x altura, como no uploader do atc1441)
          --espelho auto|sim|nao       substitui o espelho do perfil
          --inverter                   roda a imagem 180°
          --deslocar N                 move a imagem N pixels para baixo (negativo: para cima)
          --dither                     Floyd-Steinberg nos tons de cinzento

        Saída:
          --previa ficheiro.png        grava a imagem tal como deve aparecer na etiqueta
          --sem-enviar                 só gera a imagem; não liga à etiqueta
          --simular                    envia para uma etiqueta simulada e mostra os pacotes
          --verbose                    mostra todos os pacotes em hexadecimal

        Exemplos:
          etiquetas listar
          etiquetas teste --nome NEMR92943940 --previa teste.png
          etiquetas texto --nome NEMR92129491 --linhas "Olá|!Promoção"
          etiquetas imagem --nome NEMR92943940 --arquivo foto.png --dither
        """;
}
