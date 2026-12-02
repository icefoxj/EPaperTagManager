namespace Etiquetas.Core.Protocol;

/// <summary>
/// A ligação a uma etiqueta: escrever na característica de comandos (FEF1), escrever na de
/// imagem (FEF2) e receber as notificações da FEF1. Há duas implementações: a real, por
/// Bluetooth (no projeto Cli), e a <see cref="SimulatedTag"/>.
/// </summary>
public interface ITagTransport : IAsyncDisposable
{
    /// <summary>Bytes que cabem numa escrita (MTU − 3), ou null se não for conhecido.</summary>
    int? MaxWriteSize { get; }

    /// <summary>Escreve um comando (01, 02 ou 03) na FEF1.</summary>
    Task WriteCommandAsync(byte[] data, CancellationToken cancellationToken);

    /// <summary>Escreve uma parte da imagem na FEF2.</summary>
    Task WriteImageAsync(byte[] data, CancellationToken cancellationToken);

    /// <summary>Espera pela próxima notificação da FEF1. Devolve null se o tempo acabar.</summary>
    Task<byte[]?> ReadNotificationAsync(TimeSpan timeout, CancellationToken cancellationToken);

    /// <summary>Deita fora as notificações que já chegaram e ainda não foram lidas.</summary>
    void DiscardPendingNotifications();
}
