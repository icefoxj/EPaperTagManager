namespace EPaperTags.Core.Protocol;

/// <summary>
/// The link to a tag. PickSmart: write to the command characteristic (FEF1), write to the image characteristic (FEF2)
/// and receive FEF1's notifications. Poshiji (XTE): every frame goes to the write characteristic (…0001) through
/// <see cref="WriteCommandAsync"/>, and the replies come from the notify characteristic (…0002). Implementations: WinRT
/// Bluetooth (EPaperTags.Windows), <see cref="SimulatedTag"/> and <see cref="SimulatedXteTag"/>.
/// </summary>
public interface ITagTransport : IAsyncDisposable
{
    /// <summary>Bytes that fit in one write (MTU − 3), or null when unknown.</summary>
    int? MaxWriteSize { get; }

    /// <summary>Writes a command (01, 02 or 03) to FEF1, or a piece of an XTE frame to the write characteristic.</summary>
    Task WriteCommandAsync(byte[] data, CancellationToken cancellationToken);

    /// <summary>Writes an image part to FEF2 (PickSmart only).</summary>
    Task WriteImageAsync(byte[] data, CancellationToken cancellationToken);

    /// <summary>Waits for the next notification. Returns null when the time runs out.</summary>
    Task<byte[]?> ReadNotificationAsync(TimeSpan timeout, CancellationToken cancellationToken);

    /// <summary>Drops the notifications that arrived and were not read yet.</summary>
    void DiscardPendingNotifications();
}
