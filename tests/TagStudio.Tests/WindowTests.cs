using System.Runtime.ExceptionServices;
using System.Windows;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using TagStudio.Controls;
using TagStudio.ViewModels;

namespace TagStudio.Tests;

/// <summary>
/// The real window (App resources, bindings, the canvas's drawing) with gestures outside the drawing: every exception
/// the dispatcher sees fails the test (2026-12-02: a rectangle drawn outside the drawing crashed the app).
/// </summary>
public class WindowTests
{
    private static void RunSta(Action body)
    {
        ExceptionDispatchInfo? failure = null;
        var t = new Thread(() =>
        {
            try { body(); }
            catch (Exception ex) { failure = ExceptionDispatchInfo.Capture(ex); }
        });
        t.SetApartmentState(ApartmentState.STA);
        t.Start();
        t.Join();
        failure?.Throw();
    }

    private static void Pump() =>
        Dispatcher.CurrentDispatcher.Invoke(() => { }, DispatcherPriority.ApplicationIdle);

    [Fact]
    public void Gestures_outside_the_drawing_raise_nothing_in_the_window()
    {
        RunSta(() =>
        {
            var errors = new List<Exception>();
            var app = new App();
            app.InitializeComponent();
            app.DispatcherUnhandledException += (_, e) => { errors.Add(e.Exception); e.Handled = true; };
            var w = new MainWindow(new StartupOptions())
            {
                WindowStartupLocation = WindowStartupLocation.Manual,
                Left = -20000,
                Top = -20000,
                Width = 1440,
                Height = 900,
                ShowActivated = false,
            };
            w.Show();
            Pump();
            var vm = (MainViewModel)w.DataContext;
            vm.Ask = (_, _, _) => MessageBoxResult.No; // no real dialog (closing asks to discard the changes)
            var canvas = (TagCanvas)w.FindName("Canvas");

            void Render()
            {
                Pump();
                var rtb = new RenderTargetBitmap((int)w.ActualWidth, (int)w.ActualHeight, 96, 96, PixelFormats.Pbgra32);
                rtb.Render(w);
            }

            void Mouse(RoutedEvent ev)
            {
                MouseEventArgs a = ev == UIElement.MouseMoveEvent
                    ? new MouseEventArgs(System.Windows.Input.Mouse.PrimaryDevice, 0)
                    : new MouseButtonEventArgs(System.Windows.Input.Mouse.PrimaryDevice, 0, MouseButton.Left);
                a.RoutedEvent = ev;
                canvas.RaiseEvent(a);
            }

            foreach (var tool in new[] { Tool.Rect, Tool.Ellipse, Tool.Text, Tool.Line, Tool.Pen, Tool.Select })
            {
                // each tool after the previous one's element is selected: the reported crash
                foreach (var (x0, y0, x1, y1) in new[] { (-30.0, 20.0, -5.0, 60.0), (-20, -20, 330, 160) })
                {
                    vm.Tool = tool;
                    vm.PointerDown(x0, y0, Handle.None, false);
                    vm.PointerMove(x1, y1, false);
                    Render();
                    vm.PointerUp(x1, y1);
                    Render();
                    Assert.True(errors.Count == 0, $"{tool} ({x0},{y0})-({x1},{y1}): {errors.FirstOrDefault()}");
                }

                // the canvas's own handlers, with the real pointer (far outside: the window is off screen)
                vm.Tool = tool;
                Mouse(UIElement.MouseMoveEvent);
                Mouse(UIElement.MouseLeftButtonDownEvent);
                Mouse(UIElement.MouseMoveEvent);
                Mouse(UIElement.MouseLeftButtonUpEvent);
                Render();
                Assert.True(errors.Count == 0, $"{tool}, canvas handlers: {errors.FirstOrDefault()}");
            }

            w.Close();
            app.Shutdown();
        });
    }
}
