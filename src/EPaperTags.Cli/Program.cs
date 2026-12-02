using System.Text;
using EPaperTags.Cli.Cli;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Protocol;

// So that accents and symbols (—, ×) show properly in the console.
Console.OutputEncoding = Encoding.UTF8;

using var cancellation = new CancellationTokenSource();
Console.CancelKeyPress += (_, e) =>
{
    // Ctrl+C cancels instead of killing the program, so the Bluetooth link gets closed.
    e.Cancel = true;
    cancellation.Cancel();
};

Options? options = null;
try
{
    options = CommandLine.Parse(args);
    return await new CommandRunner(options, Console.Out).RunAsync(cancellation.Token);
}
catch (OptionsException ex)
{
    Console.Error.WriteLine($"Error: {ex.Message}");
    Console.Error.WriteLine("Type \"eptag help\" to see the options.");
    return 2;
}
catch (TagProtocolException ex)
{
    Console.Error.WriteLine();
    Console.Error.WriteLine($"Error talking to the tag: {ex.Message}");
    return 3;
}
catch (OperationCanceledException)
{
    Console.Error.WriteLine();
    Console.Error.WriteLine("Cancelled.");
    return 130;
}
catch (Exception ex) when (ex is IOException or InvalidDataException or NotSupportedException or DesignFormatException
                           or InvalidOperationException or UnauthorizedAccessException or ArgumentException)
{
    Console.Error.WriteLine($"Error: {ex.Message}");
    return 1;
}
catch (Exception ex)
{
    Console.Error.WriteLine($"Unexpected error: {ex.Message}");
    Console.Error.WriteLine(options?.Verbose == true ? ex.ToString() : "Use --verbose to see the details.");
    return 1;
}
