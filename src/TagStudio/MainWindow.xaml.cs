using System.Collections.Specialized;
using System.ComponentModel;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using TagStudio.Controls;
using TagStudio.ViewModels;

namespace TagStudio;

public partial class MainWindow : Window
{
    private readonly MainViewModel _vm;
    private readonly StartupOptions _opts;

    public MainWindow(StartupOptions opts)
    {
        _opts = opts;
        InitializeComponent();
        _vm = new MainViewModel { IsScreenshot = opts.IsScreenshot };
        if (opts.IsScreenshot)
        {
            _vm.Ask = (_, _, buttons) => buttons == MessageBoxButton.YesNoCancel || buttons == MessageBoxButton.YesNo ? MessageBoxResult.No : MessageBoxResult.OK;
        }
        else
        {
            _vm.Ask = (text, title, buttons) => MessageBox.Show(this, text, title, buttons);
        }

        DataContext = _vm;
        _vm.FocusTextRequested += FocusText;
        _vm.LogLines.CollectionChanged += Log_CollectionChanged;
        StateChanged += (_, _) => Root.Margin = WindowState == WindowState.Maximized ? new Thickness(7) : new Thickness(0);
        PreviewKeyDown += OnKey;
        Loaded += OnLoaded;
        Closing += OnClosing;
    }

    private void OnLoaded(object sender, RoutedEventArgs e)
    {
        if (_opts.Design is { } path)
        {
            _vm.OpenFile(Path.GetFullPath(path));
        }

        _vm.Tab = _opts.Tab;
        if (_opts.Select is int i && i >= 0 && i < _vm.Design.Elements.Count)
        {
            _vm.Selected = _vm.Design.Elements[i];
        }

        if (_opts.IsScreenshot)
        {
            WindowState = WindowState.Normal;
            Width = 1440;
            Height = 900;
            _ = RunScreenshotAsync();
        }
    }

    private void OnClosing(object? sender, CancelEventArgs e)
    {
        if (!_vm.ConfirmDiscard())
        {
            e.Cancel = true;
        }
    }

    // ---------------------------------------------------------------- keys

    private void OnKey(object sender, KeyEventArgs e)
    {
        var mods = Keyboard.Modifiers;
        bool ctrl = mods.HasFlag(ModifierKeys.Control), shift = mods.HasFlag(ModifierKeys.Shift);
        var key = e.Key == Key.System ? e.SystemKey : e.Key;

        // always
        if (ctrl && key == Key.Enter)
        {
            Run(_vm.SendCommand);
            e.Handled = true;
            return;
        }

        if (key == Key.F5)
        {
            Run(_vm.ScanCommand);
            e.Handled = true;
            return;
        }

        if (ctrl && key == Key.S)
        {
            Run(shift ? _vm.SaveAsCommand : _vm.SaveCommand);
            e.Handled = true;
            return;
        }

        if (ctrl && key == Key.O)
        {
            Run(_vm.OpenCommand);
            e.Handled = true;
            return;
        }

        if (ctrl && key == Key.N)
        {
            Run(_vm.NewCommand);
            e.Handled = true;
            return;
        }

        if (key == Key.Escape)
        {
            if (_vm.Busy)
            {
                Run(_vm.CancelCommand);
            }
            else if (MainViewModel.IsTyping)
            {
                Keyboard.Focus(Canvas);
            }
            else if (_vm.Tool != Tool.Select)
            {
                _vm.Tool = Tool.Select;
            }
            else
            {
                _vm.Selected = null;
            }

            e.Handled = true;
            return;
        }

        // in a text box, the box gets the keys (its own undo, arrows, letters)
        if (MainViewModel.IsTyping || !_vm.TabDesignOn)
        {
            return;
        }

        if (ctrl)
        {
            switch (key)
            {
                case Key.Z when shift:
                case Key.Y:
                    Run(_vm.RedoCommand);
                    e.Handled = true;
                    break;
                case Key.Z:
                    Run(_vm.UndoCommand);
                    e.Handled = true;
                    break;
                case Key.D:
                    Run(_vm.DuplicateCommand);
                    e.Handled = true;
                    break;
            }

            return;
        }

        int step = shift ? 8 : 1;
        switch (key)
        {
            case Key.Delete or Key.Back:
                Run(_vm.DeleteCommand);
                break;
            case Key.Left:
                _vm.Nudge(-step, 0);
                break;
            case Key.Right:
                _vm.Nudge(step, 0);
                break;
            case Key.Up:
                _vm.Nudge(0, -step);
                break;
            case Key.Down:
                _vm.Nudge(0, step);
                break;
            case Key.V: _vm.Tool = Tool.Select; break;
            case Key.T: _vm.Tool = Tool.Text; break;
            case Key.R: _vm.Tool = Tool.Rect; break;
            case Key.E: _vm.Tool = Tool.Ellipse; break;
            case Key.L: _vm.Tool = Tool.Line; break;
            case Key.P: _vm.Tool = Tool.Pen; break;
            case Key.F: _vm.Tool = Tool.Fill; break;
            case Key.X: _vm.Tool = Tool.Eraser; break;
            case Key.I: _vm.Tool = Tool.Image; break;
            case Key.D1 or Key.NumPad1: _vm.InkBlack = true; break;
            case Key.D2 or Key.NumPad2: _vm.InkWhite = true; break;
            case Key.D3 or Key.NumPad3: _vm.InkRed = true; break;
            case Key.D4 or Key.NumPad4: _vm.InkYellow = true; break;
            default:
                return;
        }

        e.Handled = true;
    }

    private static void Run(ICommand c)
    {
        if (c.CanExecute(null))
        {
            c.Execute(null);
        }
    }

    /// <summary>Puts the caret in the TEXT property (after the TEXT tool made a box, or a double click).</summary>
    private void FocusText()
    {
        Dispatcher.BeginInvoke(DispatcherPriority.Loaded, () =>
        {
            if (Find<TextBox>(PropertyList, t => t.Tag as string == "text" && t.IsVisible) is { } box)
            {
                box.Focus();
                box.SelectAll();
            }
        });
    }

    private static T? Find<T>(DependencyObject root, Func<T, bool> match) where T : DependencyObject
    {
        for (int i = 0; i < VisualTreeHelper.GetChildrenCount(root); i++)
        {
            var child = VisualTreeHelper.GetChild(root, i);
            if (child is T t && match(t))
            {
                return t;
            }

            if (Find(child, match) is { } found)
            {
                return found;
            }
        }

        return null;
    }

    private void Log_CollectionChanged(object? sender, NotifyCollectionChangedEventArgs e)
    {
        if (e.Action == NotifyCollectionChangedAction.Add)
        {
            Dispatcher.BeginInvoke(DispatcherPriority.Background, () =>
            {
                if (_vm.LogLines.Count > 0)
                {
                    LogList.ScrollIntoView(_vm.LogLines[^1]);
                }
            });
        }
    }

    // ---------------------------------------------------------------- screenshot mode (docs)

    private async Task RunScreenshotAsync()
    {
        try
        {
            if (_opts.Tab == "log")
            {
                // a send to the simulated tag fills the log with the real protocol exchange
                _vm.Simulate = true;
                _vm.LogPackets = true;
                await _vm.SendCommand.ExecuteAsync(null);
                _vm.LogPackets = false;
            }

            await Task.Delay(600);
            await Dispatcher.InvokeAsync(() => { }, DispatcherPriority.ApplicationIdle);
            SavePng(_opts.Screenshot!);
        }
        catch (Exception ex)
        {
            File.WriteAllText(Path.ChangeExtension(_opts.Screenshot!, ".error.txt"), ex.ToString());
        }
        finally
        {
            _vm.IsScreenshot = true;
            Application.Current.Shutdown();
        }
    }

    private void SavePng(string path)
    {
        Root.UpdateLayout();
        int w = (int)Math.Ceiling(Root.ActualWidth), h = (int)Math.Ceiling(Root.ActualHeight);
        var rtb = new RenderTargetBitmap(w, h, 96, 96, PixelFormats.Pbgra32);
        var dv = new DrawingVisual();
        using (var dc = dv.RenderOpen())
        {
            dc.DrawRectangle(Theme.Bg, null, new Rect(0, 0, w, h));
            dc.DrawRectangle(new VisualBrush(Root), null, new Rect(0, 0, w, h));
        }

        rtb.Render(dv);
        var enc = new PngBitmapEncoder();
        enc.Frames.Add(BitmapFrame.Create(rtb));
        Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(path))!);
        using var fs = File.Create(path);
        enc.Save(fs);
    }

    // ---------------------------------------------------------------- caption buttons

    private void Minimize_Click(object sender, RoutedEventArgs e) => WindowState = WindowState.Minimized;

    private void Maximize_Click(object sender, RoutedEventArgs e) =>
        WindowState = WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized;

    private void Close_Click(object sender, RoutedEventArgs e) => Close();
}
