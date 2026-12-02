using Etiquetas.Cli.Bluetooth;
using Etiquetas.Cli.Config;
using Etiquetas.Cli.Rendering;
using Etiquetas.Core.Advertising;
using Etiquetas.Core.Encoding;
using Etiquetas.Core.Imaging;
using Etiquetas.Core.Protocol;

namespace Etiquetas.Cli.Cli;

/// <summary>Executa os comandos listar, texto, imagem e teste.</summary>
public sealed class CommandRunner(Options options, TextWriter output)
{
    private readonly TagSettings _settings = TagSettings.Load(TagSettings.DefaultPath);

    /// <summary>A etiqueta escolhida: endereço, nome e, se veio no anúncio, o tipo.</summary>
    private sealed record TargetTag(ulong? Address, string? Name, TagAdvertisement? Advertisement);

    public Task<int> RunAsync(CancellationToken cancellationToken) => options.Command switch
    {
        "listar" => ListAsync(cancellationToken),
        "texto" or "imagem" or "teste" => DrawAndSendAsync(cancellationToken),
        _ => Task.FromResult(ShowHelp()),
    };

    private int ShowHelp()
    {
        output.WriteLine(CommandLine.Help);
        return 0;
    }

    // ------------------------------------------------------------------ listar

    private async Task<int> ListAsync(CancellationToken cancellationToken)
    {
        output.WriteLine($"A procurar etiquetas durante {options.ScanSeconds} s...");
        var (tags, devicesSeen) = await TagScanner.ScanAsync(TimeSpan.FromSeconds(options.ScanSeconds), null, null, cancellationToken);
        if (tags.Count == 0)
        {
            output.WriteLine(devicesSeen == 0
                ? "Não recebi nenhum anúncio Bluetooth. Confirme que o Bluetooth está ligado."
                : $"Vi {devicesSeen} aparelhos Bluetooth, mas nenhum parece uma etiqueta. Aproxime as etiquetas do PC.");
            return 1;
        }

        output.WriteLine();
        output.WriteLine($"{"Nome",-14} {"Endereço",-17} {"RSSI",5} {"Bateria",8}  {"Tipo",-5} Perfil");
        foreach (var tag in tags)
        {
            var adv = tag.Advertisement;
            string battery = adv is null ? "—" : $"{adv.BatteryVolts:0.0} V";
            string type = adv is null ? "—" : $"{adv.TypeCode:X4}";
            output.WriteLine(
                $"{tag.Name ?? "(sem nome)",-14} {TagAddress.Format(tag.Address),-17} {tag.Rssi,5} {battery,8}  {type,-5} {DescribeProfile(tag)}");
        }

        if (tags.Any(tag => tag.Advertisement is null))
        {
            output.WriteLine();
            output.WriteLine("— = a etiqueta não anunciou dados de fabricante 0x5053. Indique o tipo com --tipo ou no etiquetas.json.");
        }

        return 0;
    }

    private string DescribeProfile(FoundTag tag)
    {
        try
        {
            if (_settings.Find(tag.Name)?.Type is { } typeText)
            {
                return $"{ProfileCatalog.ForType(CommandLine.ParseType(typeText)).Profile.Name} (etiquetas.json)";
            }

            if (tag.Advertisement is { } adv)
            {
                var lookup = ProfileCatalog.ForType(adv.TypeCode);
                return $"{lookup.Profile.Name} ({lookup.Origin})";
            }

            return "desconhecido";
        }
        catch (Exception ex) when (ex is OptionsException or NotSupportedException)
        {
            return ex.Message;
        }
    }

    // ------------------------------------------------------- texto, imagem, teste

    private async Task<int> DrawAndSendAsync(CancellationToken cancellationToken)
    {
        // 1. Que etiqueta?
        var target = await ResolveTargetAsync(cancellationToken);

        // 2. Que perfil?
        var (profile, origin) = ResolveProfile(target);
        output.WriteLine($"Perfil ({origin}): {profile}");

        // 3. Desenhar deitado, inverter/deslocar se pedido, reduzir a preto/branco/vermelho.
        var drawing = Draw(profile);
        if (options.Invert)
        {
            drawing = ImageTransforms.RotateCounterClockwise(drawing, 180);
        }

        if (options.Shift != 0)
        {
            drawing = ImageTransforms.Shift(drawing, 0, options.Shift, Rgb.White);
        }

        var quantized = BwrQuantizer.Quantize(drawing, profile.HasSecondColor, options.Dither);
        if (options.Preview is { } previewPath)
        {
            LandscapeRenderer.SavePng(quantized, previewPath);
            output.WriteLine($"Prévia gravada em {Path.GetFullPath(previewPath)}.");
        }

        // 4. Rodar e espelhar para o canvas de varrimento, e codificar.
        var scan = ImageEncoder.ToScanCanvas(quantized, profile);
        byte[] payload = ImageEncoder.Encode(scan, profile);
        output.WriteLine($"Imagem codificada: {payload.Length} bytes.");

        if (options.NoSend)
        {
            output.WriteLine("Não enviei nada (--sem-enviar).");
            return 0;
        }

        // 5. Enviar.
        return await SendAsync(target, payload, cancellationToken);
    }

    private async Task<TargetTag> ResolveTargetAsync(CancellationToken cancellationToken)
    {
        string? name = options.Name;
        ulong? address = null;
        if (options.Address is { } addressText)
        {
            address = TagAddress.Parse(addressText)
                ?? throw new OptionsException($"Endereço inválido: \"{addressText}\". Use o formato FF:FF:92:94:39:40.");
        }
        else if (name is not null)
        {
            address = TagAddress.FromName(name);
        }

        bool sendsForReal = !options.NoSend && !options.Simulate;
        bool typeKnown = options.Type is not null
            || _settings.Find(name)?.Type is not null
            || (address is ulong a && _settings.FindByAddress(a)?.Type is not null);

        // Sem envio real só vale a pena procurar se for preciso o tipo do anúncio.
        if (!sendsForReal && (typeKnown || (name is null && address is null)))
        {
            return new TargetTag(address, name, null);
        }

        // A procura é sempre precisa para enviar: o Windows só liga a etiquetas não
        // emparelhadas que viu numa procura recente.
        output.WriteLine($"A procurar {name ?? (address is ulong known ? TagAddress.Format(known) : "etiquetas")} (até {options.ScanSeconds} s)...");
        bool lookingForOne = name is not null || address is not null;
        var (tags, _) = await TagScanner.ScanAsync(
            TimeSpan.FromSeconds(options.ScanSeconds),
            tag => lookingForOne && Matches(tag, address, name) && (typeKnown || tag.Advertisement is not null),
            address,
            cancellationToken);

        FoundTag? match;
        if (lookingForOne)
        {
            match = tags.FirstOrDefault(tag => Matches(tag, address, name));
        }
        else if (tags.Count == 1)
        {
            match = tags[0];
        }
        else
        {
            throw new OptionsException(tags.Count == 0
                ? "Não encontrei nenhuma etiqueta."
                : $"Encontrei {tags.Count} etiquetas; escolha uma com --nome: " +
                  string.Join(", ", tags.Select(tag => tag.Name ?? TagAddress.Format(tag.Address))) + ".");
        }

        if (match is null)
        {
            // Uma etiqueta ligada não se anuncia. Se o Windows ainda tiver uma ligação aberta
            // (de outro programa, ou de um envio anterior que outro programa não deixou fechar),
            // é por isso que não aparece.
            if (sendsForReal && address is ulong held && await WinRtTagTransport.IsConnectedAsync(held, cancellationToken))
            {
                throw new OptionsException(
                    $"A etiqueta {TagAddress.Format(held)} não se anuncia porque o Windows ainda tem uma ligação aberta a ela. " +
                    "Feche os programas que estiveram ligados à etiqueta (por exemplo, o uploader do atc1441 no browser), " +
                    "ou desligue e volte a ligar o Bluetooth do Windows, e tente outra vez.");
            }

            if (sendsForReal)
            {
                throw new OptionsException(
                    $"Não encontrei a etiqueta {name ?? TagAddress.Format(address!.Value)} em {options.ScanSeconds} s. " +
                    "Aproxime-a do PC ou aumente --segundos.");
            }

            return new TargetTag(address, name, null);
        }

        output.WriteLine($"Encontrei {match.Name ?? "(sem nome)"} em {TagAddress.Format(match.Address)} (RSSI {match.Rssi} dBm).");
        return new TargetTag(match.Address, match.Name ?? name, match.Advertisement);
    }

    private static bool Matches(FoundTag tag, ulong? address, string? name) =>
        (address is ulong a && tag.Address == a)
        || (name is not null && string.Equals(tag.Name, name, StringComparison.OrdinalIgnoreCase));

    /// <summary>
    /// O tipo vem, por esta ordem, de --tipo, do etiquetas.json ou do anúncio. Depois
    /// aplicam-se as substituições de resolução e de espelho.
    /// </summary>
    private (TagProfile Profile, string Origin) ResolveProfile(TargetTag target)
    {
        var entry = _settings.Find(target.Name)
            ?? (target.Address is ulong address ? _settings.FindByAddress(address) : null);

        ushort type;
        string source;
        if (options.Type is { } typeText)
        {
            type = CommandLine.ParseType(typeText);
            source = "--tipo";
        }
        else if (entry?.Type is { } fileType)
        {
            type = CommandLine.ParseType(fileType);
            source = "etiquetas.json";
        }
        else if (target.Advertisement is { } adv)
        {
            type = adv.TypeCode;
            source = "anúncio Bluetooth";
        }
        else
        {
            throw new OptionsException(
                "Não sei o tipo desta etiqueta, porque o anúncio não o traz. Use --tipo (por exemplo 0033 para a de 2,9\" " +
                "ou 410B para a de 2,1\") ou acrescente-a ao etiquetas.json.");
        }

        var lookup = ProfileCatalog.ForType(type);
        var profile = lookup.Profile;

        var scanSize = options.ScanSize ?? (entry?.Resolution is { } resolution ? CommandLine.ParseSize(resolution) : null);
        if (scanSize is { } size)
        {
            profile = profile.WithScanSize(size.Width, size.Height);
        }

        bool? mirror = options.Mirror ?? entry?.Mirror;
        if (mirror is bool mirrorX && mirrorX != profile.MirrorX)
        {
            profile = profile with { MirrorX = mirrorX, Name = $"{profile.Name}, espelho {(mirrorX ? "ligado" : "desligado")}" };
        }

        return (profile, $"tipo 0x{type:X4} de {source}, {lookup.Origin}");
    }

    private RgbaImage Draw(TagProfile profile) => options.Command switch
    {
        "texto" => LandscapeRenderer.RenderText(profile.Width, profile.Height, profile.VisibleHeight, ParseLines(options.Lines!, profile.HasSecondColor)),
        "imagem" => LandscapeRenderer.RenderImage(profile.Width, profile.Height, profile.VisibleHeight, options.File!),
        _ => LandscapeRenderer.RenderTestPattern(profile.Width, profile.Height, profile.VisibleHeight, profile.HasSecondColor),
    };

    /// <summary>"|" separa as linhas; "!" no início põe a linha a vermelho.</summary>
    private List<TextLine> ParseLines(string text, bool allowRed)
    {
        var lines = text.Split('|')
            .Select(part => part.StartsWith('!') ? new TextLine(part[1..], true) : new TextLine(part, false))
            .ToList();

        if (!allowRed && lines.Any(line => line.Red))
        {
            output.WriteLine("Aviso: esta etiqueta não tem vermelho; as linhas com ! ficam a preto.");
            lines = lines.Select(line => line with { Red = false }).ToList();
        }

        return lines;
    }

    private async Task<int> SendAsync(TargetTag target, byte[] payload, CancellationToken cancellationToken)
    {
        Action<string>? log = options.Verbose ? output.WriteLine : null;
        var progress = new ConsoleProgress(output, enabled: !options.Verbose);

        if (options.Simulate)
        {
            var simulated = new SimulatedTag();
            output.WriteLine("A enviar para uma etiqueta simulada...");
            PrintResult(await new ImageUploader(simulated, log: log).UploadAsync(payload, progress, cancellationToken));
            PrintSimulation(simulated, payload);
            return 0;
        }

        ulong address = target.Address ?? throw new OptionsException("Falta o endereço da etiqueta.");
        PrintResult(await SendToRealTagAsync(address, payload, log, progress, cancellationToken));

        // As fontes desligam logo depois do 05 08, e algumas etiquetas só atualizam o ecrã
        // quando a ligação fecha. Confirma-se que o Windows a fechou mesmo.
        output.WriteLine("A fechar a ligação Bluetooth...");
        if (await WinRtTagTransport.WaitForDisconnectAsync(address, cancellationToken))
        {
            output.WriteLine("Ligação fechada. A etiqueta vai atualizar o ecrã agora (numa BWR o ecrã pisca durante 15 a 30 s).");
        }
        else
        {
            output.WriteLine(
                "Atenção: ao fim de 18 s, o Windows ainda não fechou a ligação, e a etiqueta só atualiza quando ela fechar. " +
                "Se o ecrã não mudar dentro de um minuto, feche os outros programas que estiveram ligados à etiqueta " +
                "(por exemplo, o uploader do atc1441 no browser) ou desligue e volte a ligar o Bluetooth do Windows.");
        }

        return 0;
    }

    /// <summary>
    /// Liga, envia e fecha. Está num método à parte para que, quando termina, não fique
    /// nenhuma referência aos objetos Bluetooth (o Windows só fecha a ligação sem elas).
    /// </summary>
    private async Task<UploadResult> SendToRealTagAsync(
        ulong address,
        byte[] payload,
        Action<string>? log,
        IProgress<UploadProgress> progress,
        CancellationToken cancellationToken)
    {
        output.WriteLine($"A ligar a {TagAddress.Format(address)}...");
        await using var transport = await WinRtTagTransport.ConnectAsync(address, log, cancellationToken);
        return await new ImageUploader(transport, log: log).UploadAsync(payload, progress, cancellationToken);
    }

    private void PrintResult(UploadResult result)
    {
        output.WriteLine();
        output.WriteLine(
            $"Enviado: {result.PartCount} partes de até {result.PartSize} bytes, {result.Resends} reenvios, {result.Elapsed.TotalSeconds:0.0} s.");
    }

    /// <summary>Mostra a sequência que foi escrita na etiqueta simulada.</summary>
    private void PrintSimulation(SimulatedTag tag, byte[] payload)
    {
        if (!options.Verbose)
        {
            output.WriteLine();
            output.WriteLine("Sequência escrita na etiqueta simulada:");
            foreach (var packet in tag.Written)
            {
                string bytes = packet.Data.Length <= 12
                    ? Packets.ToHex(packet.Data)
                    : $"{Packets.ToHex(packet.Data.AsSpan(0, 12))} ... ({packet.Data.Length} bytes)";
                output.WriteLine($"  {packet.Target}  {bytes}");
            }
        }

        bool same = tag.Received is { } received && received.AsSpan().SequenceEqual(payload);
        output.WriteLine(same
            ? $"A etiqueta simulada recebeu os {payload.Length} bytes certos."
            : "Atenção: a etiqueta simulada recebeu dados diferentes dos enviados.");
    }

    /// <summary>Mostra "Parte 12/40" na mesma linha (ou de 10 em 10, se a saída for redirecionada).</summary>
    private sealed class ConsoleProgress(TextWriter output, bool enabled) : IProgress<UploadProgress>
    {
        public void Report(UploadProgress value)
        {
            if (!enabled)
            {
                return;
            }

            string text = $"Parte {value.Part + 1}/{value.PartCount}{(value.IsResend ? " (reenvio)" : "")}";
            if (Console.IsOutputRedirected)
            {
                if (value.Part % 10 == 0 || value.Part + 1 == value.PartCount)
                {
                    output.WriteLine(text);
                }
            }
            else
            {
                output.Write($"\r{text,-32}");
            }
        }
    }
}
