using System.Diagnostics;

namespace Etiquetas.Core.Protocol;

/// <summary>Tempos e limites do envio. Os valores por omissão vêm do hass-ble-esl (const.py).</summary>
public sealed class UploadOptions
{
    /// <summary>Pausa depois de ativar as notificações e antes do primeiro 01.</summary>
    public TimeSpan NotifySettle { get; init; } = TimeSpan.FromMilliseconds(200);

    /// <summary>Quanto esperar pela resposta a cada tentativa do 01.</summary>
    public TimeSpan StartProbeTimeout { get; init; } = TimeSpan.FromMilliseconds(400);

    /// <summary>Quantas vezes tentar o 01 (a etiqueta pode ignorar o primeiro).</summary>
    public int StartProbeAttempts { get; init; } = 3;

    /// <summary>Quanto esperar por qualquer outra resposta.</summary>
    public TimeSpan ReplyTimeout { get; init; } = TimeSpan.FromSeconds(10);

    /// <summary>Desiste quando a etiqueta pede a mesma parte este número de vezes seguidas.</summary>
    public int MaxSamePartRequests { get; init; } = 6;

    /// <summary>
    /// Pausa antes de cada reenvio: no n-ésimo pedido seguido da mesma parte espera
    /// ResendBackoff × (n − 1), como no hass-ble-esl.
    /// </summary>
    public TimeSpan ResendBackoff { get; init; } = TimeSpan.FromMilliseconds(50);

    /// <summary>Tamanho de parte que todas as fontes observaram; outro valor gera um aviso.</summary>
    public int ExpectedPartSize { get; init; } = 240;
}

/// <summary>Uma parte acabada de enviar.</summary>
public sealed record UploadProgress(int Part, int PartCount, bool IsResend);

/// <summary>Resumo de um envio bem-sucedido.</summary>
public sealed record UploadResult(int PartCount, int PartSize, int Sends, int Resends, TimeSpan Elapsed);

/// <summary>
/// A sequência completa: 01 → 02 → 03 → partes pedidas pela etiqueta → 05 08.
/// </summary>
public sealed class ImageUploader(ITagTransport transport, UploadOptions? options = null, Action<string>? log = null)
{
    private readonly UploadOptions _options = options ?? new UploadOptions();

    public async Task<UploadResult> UploadAsync(
        byte[] payload,
        IProgress<UploadProgress>? progress = null,
        CancellationToken cancellationToken = default)
    {
        if (payload.Length == 0)
        {
            throw new ArgumentException("Não há nada para enviar.", nameof(payload));
        }

        var clock = Stopwatch.StartNew();

        // Dar tempo à etiqueta depois de ativar as notificações (hass-ble-esl: NOTIFY_SETTLE_S).
        await Task.Delay(_options.NotifySettle, cancellationToken);

        int messageSize = await StartAsync(cancellationToken);
        int partSize = messageSize - 4;
        if (partSize <= 0)
        {
            throw new TagProtocolException($"A etiqueta indicou mensagens de {messageSize} bytes, o que não faz sentido.");
        }

        if (partSize != _options.ExpectedPartSize)
        {
            Log($"Aviso: a etiqueta pediu partes de {partSize} bytes (as fontes indicam {_options.ExpectedPartSize}).");
        }

        if (transport.MaxWriteSize is int maxWrite && maxWrite < messageSize)
        {
            throw new TagProtocolException(
                $"Esta ligação só deixa escrever {maxWrite} bytes de cada vez (MTU {maxWrite + 3}), " +
                $"mas cada parte tem {messageSize} bytes. Era preciso um MTU de pelo menos {messageSize + 3}.");
        }

        await SendCommandAsync(Packets.Size(payload.Length), cancellationToken);
        var sizeReply = await ExpectReplyAsync(cancellationToken, ignoreLateStartReplies: true);
        if (sizeReply is not SizeReply { Status: 0 })
        {
            throw new TagProtocolException($"A etiqueta recusou o tamanho de {payload.Length} bytes ({sizeReply}).");
        }

        await SendCommandAsync(Packets.ImageStart(), cancellationToken);
        var firstRequest = await ExpectReplyAsync(cancellationToken);
        if (firstRequest is not PartRequest request)
        {
            throw new TagProtocolException($"Resposta inesperada ao comando 03 ({firstRequest}).");
        }

        return await SendPartsAsync(payload, partSize, request.Part, progress, clock, cancellationToken);
    }

    /// <summary>
    /// Envia o 01 até <see cref="UploadOptions.StartProbeAttempts"/> vezes, porque a etiqueta
    /// pode ignorar o primeiro logo a seguir a ativar as notificações (hass-ble-esl).
    /// </summary>
    private async Task<int> StartAsync(CancellationToken cancellationToken)
    {
        for (int attempt = 1; attempt <= _options.StartProbeAttempts; attempt++)
        {
            transport.DiscardPendingNotifications();
            await SendCommandAsync(Packets.Start(), cancellationToken);

            byte[]? data = await transport.ReadNotificationAsync(_options.StartProbeTimeout, cancellationToken);
            if (data is null)
            {
                Log($"Sem resposta ao 01 (tentativa {attempt} de {_options.StartProbeAttempts}).");
                continue;
            }

            Log($"← FEF1 {Packets.ToHex(data)}");
            return TagReply.Parse(data) is StartReply start
                ? start.MessageSize
                : throw new TagProtocolException($"Resposta inesperada ao comando 01: {Packets.ToHex(data)}.");
        }

        throw new TagProtocolException(
            $"A etiqueta não respondeu ao comando 01 depois de {_options.StartProbeAttempts} tentativas. " +
            "Confirme que está perto e que nenhum outro programa (nRF Connect, browser) está ligado a ela.");
    }

    private async Task<UploadResult> SendPartsAsync(
        byte[] payload,
        int partSize,
        int firstPart,
        IProgress<UploadProgress>? progress,
        Stopwatch clock,
        CancellationToken cancellationToken)
    {
        int total = Packets.PartCount(payload.Length, partSize);
        int part = firstPart;
        int lastRequested = firstPart;
        int sameCount = 1;
        int sends = 0;
        int resends = 0;

        while (true)
        {
            if (part < 0 || part >= total)
            {
                throw new TagProtocolException($"A etiqueta pediu a parte {part}, mas só há {total} (de 0 a {total - 1}).");
            }

            byte[] packet = Packets.Part(part, payload, partSize);
            Log($"→ FEF2 {Packets.ToHex(packet)}");
            await transport.WriteImageAsync(packet, cancellationToken);
            sends++;
            progress?.Report(new UploadProgress(part, total, sameCount > 1));

            var reply = await ExpectReplyAsync(cancellationToken);
            switch (reply)
            {
                case TransferDone:
                    // Um "acabei" antes da última parte é uma transferência incompleta.
                    if (part + 1 < total)
                    {
                        throw new TagProtocolException(
                            $"A etiqueta respondeu 05 08 depois da parte {part}, mas ainda faltavam {total - part - 1} partes.");
                    }

                    return new UploadResult(total, partSize, sends, resends, clock.Elapsed);

                case PartRequest next when next.Part == lastRequested:
                    sameCount++;
                    resends++;
                    if (sameCount >= _options.MaxSamePartRequests)
                    {
                        throw new TagProtocolException(
                            $"A transferência parou: a etiqueta pediu a parte {next.Part} {sameCount} vezes seguidas.");
                    }

                    Log($"A etiqueta pediu de novo a parte {next.Part}; reenvio n.º {sameCount - 1}.");
                    // Uma etiqueta que ainda está a guardar a parte anterior costuma recusar
                    // um reenvio imediato (hass-ble-esl).
                    await Task.Delay(_options.ResendBackoff * (sameCount - 1), cancellationToken);
                    part = next.Part;
                    break;

                case PartRequest next:
                    sameCount = 1;
                    lastRequested = next.Part;
                    part = next.Part;
                    break;

                case TransferError error:
                    throw new TagProtocolException($"A etiqueta devolveu o erro 05 {error.Code:X2} depois da parte {part}.");

                default:
                    throw new TagProtocolException($"Resposta inesperada depois da parte {part} ({reply}).");
            }
        }
    }

    private async Task SendCommandAsync(byte[] packet, CancellationToken cancellationToken)
    {
        Log($"→ FEF1 {Packets.ToHex(packet)}");
        await transport.WriteCommandAsync(packet, cancellationToken);
    }

    private async Task<TagReply> ExpectReplyAsync(CancellationToken cancellationToken, bool ignoreLateStartReplies = false)
    {
        while (true)
        {
            byte[] data = await transport.ReadNotificationAsync(_options.ReplyTimeout, cancellationToken)
                ?? throw new TagProtocolException(
                    $"A etiqueta deixou de responder (esperei {_options.ReplyTimeout.TotalSeconds:0.#} s).");

            Log($"← FEF1 {Packets.ToHex(data)}");
            var reply = TagReply.Parse(data);

            // Se um 01 repetido teve resposta atrasada, essa resposta chega agora: ignora-se.
            if (ignoreLateStartReplies && reply is StartReply)
            {
                Log("Resposta atrasada a um 01 repetido; ignorada.");
                continue;
            }

            return reply;
        }
    }

    private void Log(string message) => log?.Invoke(message);
}
