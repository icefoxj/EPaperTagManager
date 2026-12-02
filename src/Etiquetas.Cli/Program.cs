using System.Text;
using Etiquetas.Cli.Cli;
using Etiquetas.Core.Protocol;

// Para os acentos e os símbolos (—, ×) aparecerem bem na consola.
Console.OutputEncoding = Encoding.UTF8;

using var cancellation = new CancellationTokenSource();
Console.CancelKeyPress += (_, e) =>
{
    // Ctrl+C: em vez de matar o programa, cancela, para a ligação Bluetooth ser fechada.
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
    Console.Error.WriteLine($"Erro: {ex.Message}");
    Console.Error.WriteLine("Escreva \"etiquetas ajuda\" para ver as opções.");
    return 2;
}
catch (TagProtocolException ex)
{
    Console.Error.WriteLine();
    Console.Error.WriteLine($"Erro na comunicação com a etiqueta: {ex.Message}");
    return 3;
}
catch (OperationCanceledException)
{
    Console.Error.WriteLine();
    Console.Error.WriteLine("Cancelado.");
    return 130;
}
catch (Exception ex) when (ex is IOException or InvalidDataException or NotSupportedException
                           or InvalidOperationException or UnauthorizedAccessException)
{
    Console.Error.WriteLine($"Erro: {ex.Message}");
    return 1;
}
catch (Exception ex)
{
    Console.Error.WriteLine($"Erro inesperado: {ex.Message}");
    Console.Error.WriteLine(options?.Verbose == true ? ex.ToString() : "Use --verbose para ver os detalhes.");
    return 1;
}
