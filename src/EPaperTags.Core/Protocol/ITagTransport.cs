namespace EPaperTags.Core.Protocol;

/// <summary>
/// The link to a tag: write to the command characteristic (FEF1), write to the image characteristic (FEF2) and
/// receive FEF1's notifications. Implementations: WinRT Bluetooth (EPaperTags.Windows) and <see cref="SimulatedTag"/>.
/// </summary>
public interface ITagTransport : IAsyncDisposable
{
    /// <summary>Bytes that fit in one write (MTU − 3), or null when unknown.</summary>
    int? MaxWriteSize { get; }

    /// <summary>Writes a command (01, 02 or 03) to FEF1.</summary>
    Task WriteCommandAsync(byte[] data, CancellationToken cancellationToken);

    /// <summary>Writes an image part to FEF2.</summary>
    Task WriteImageAsync(byte[] data, CancellationToken cancellationToken);

    /// <summary>Waits for the next FEF1 notification. Returns null when the time runs out.</summary>
    Task<byte[]?> ReadNotificationAsync(TimeSpan timeout, CancellationToken cancellationToken);

    /// <summary>Drops the notifications that arrived and were not read yet.</summary>
    void DiscardPendingNotifications();
}
