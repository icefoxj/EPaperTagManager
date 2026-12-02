using System.Globalization;
using System.Windows;

namespace TagStudio;

/// <summary>
/// ET-01 Tag Studio: design, edit and send images to e-paper tags (docs/design.md §9, docs/manual). Command line:
/// <code>
///   [file.eptag]                       open a design
///   --design &lt;file.eptag&gt;              the same
///   --tab design|tags|log              the tab shown at start
///   --screenshot &lt;out.png&gt;              render the window to a PNG and exit (docs)
/// </code>
/// </summary>
public partial class App : Application
{
    protected override void OnStartup(StartupEventArgs e)
    {
        // English UI with '.' decimals everywhere, whatever the Windows region is
        CultureInfo.DefaultThreadCurrentCulture = CultureInfo.InvariantCulture;
        CultureInfo.DefaultThreadCurrentUICulture = CultureInfo.InvariantCulture;
        CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        CultureInfo.CurrentUICulture = CultureInfo.InvariantCulture;
        base.OnStartup(e);
        var opts = StartupOptions.Parse(e.Args);
        DispatcherUnhandledException += (_, args) =>
        {
            if (opts.IsScreenshot)
            {
                // no dialog in screenshot mode: write the error next to the PNG and stop
                System.IO.File.WriteAllText(System.IO.Path.ChangeExtension(opts.Screenshot!, ".error.txt"), args.Exception.ToString());
                args.Handled = true;
                Shutdown(1);
                return;
            }

            MessageBox.Show(args.Exception.ToString(), "ET-01 Tag Studio: unexpected error", MessageBoxButton.OK, MessageBoxImage.Error);
            args.Handled = true;
        };
        var w = new MainWindow(opts);
        MainWindow = w;
        w.Show();
    }
}

/// <summary>The command-line options (all optional).</summary>
public sealed record StartupOptions
{
    public static readonly string[] TabNames = ["design", "tags", "log"];

    /// <summary>PNG to write in screenshot mode (null = normal start).</summary>
    public string? Screenshot { get; init; }

    public string Tab { get; init; } = "design";
    public string? Design { get; init; }

    /// <summary>Screenshot mode: the element to select (index), to show the handles and the properties.</summary>
    public int? Select { get; init; }

    public bool IsScreenshot => Screenshot is not null;

    public static StartupOptions Parse(string[] a)
    {
        var o = new StartupOptions();
        for (int i = 0; i < a.Length; i++)
        {
            string k = a[i].ToLowerInvariant();
            bool more = i + 1 < a.Length;
            if (k == "--screenshot" && more)
            {
                o = o with { Screenshot = a[++i] };
            }
            else if (k == "--tab" && more)
            {
                string t = a[++i].ToLowerInvariant();
                if (TabNames.Contains(t))
                {
                    o = o with { Tab = t };
                }
            }
            else if (k == "--design" && more)
            {
                o = o with { Design = a[++i] };
            }
            else if (k == "--select" && more && int.TryParse(a[++i], CultureInfo.InvariantCulture, out int s))
            {
                o = o with { Select = s };
            }
            else if (!k.StartsWith("--", StringComparison.Ordinal) && k.EndsWith(".eptag", StringComparison.Ordinal))
            {
                o = o with { Design = a[i] };
            }
        }

        return o;
    }
}
