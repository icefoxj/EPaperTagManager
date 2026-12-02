using System.Windows;
using System.Windows.Media;

namespace TagStudio.Controls;

/// <summary>Text in the house mech stroke font (<see cref="MechFont"/>).</summary>
public sealed class MechText : FrameworkElement
{
    public static readonly DependencyProperty TextProperty = DependencyProperty.Register(nameof(Text), typeof(string), typeof(MechText),
        new FrameworkPropertyMetadata("", FrameworkPropertyMetadataOptions.AffectsMeasure | FrameworkPropertyMetadataOptions.AffectsRender));

    public static readonly DependencyProperty CapProperty = DependencyProperty.Register(nameof(Cap), typeof(double), typeof(MechText),
        new FrameworkPropertyMetadata(11.0, FrameworkPropertyMetadataOptions.AffectsMeasure | FrameworkPropertyMetadataOptions.AffectsRender));

    /// <summary>Stroke width; NaN = automatic (about cap/7, at least 1.3 px).</summary>
    public static readonly DependencyProperty WeightProperty = DependencyProperty.Register(nameof(Weight), typeof(double), typeof(MechText),
        new FrameworkPropertyMetadata(double.NaN, FrameworkPropertyMetadataOptions.AffectsMeasure | FrameworkPropertyMetadataOptions.AffectsRender));

    public static readonly DependencyProperty ForegroundProperty = DependencyProperty.Register(nameof(Foreground), typeof(Brush), typeof(MechText),
        new FrameworkPropertyMetadata(Brushes.White, FrameworkPropertyMetadataOptions.AffectsRender | FrameworkPropertyMetadataOptions.Inherits));

    public string Text { get => (string)GetValue(TextProperty); set => SetValue(TextProperty, value); }
    public double Cap { get => (double)GetValue(CapProperty); set => SetValue(CapProperty, value); }
    public double Weight { get => (double)GetValue(WeightProperty); set => SetValue(WeightProperty, value); }
    public Brush Foreground { get => (Brush)GetValue(ForegroundProperty); set => SetValue(ForegroundProperty, value); }

    private double EffectiveWeight => double.IsNaN(Weight) ? Math.Max(1.3, Math.Round(Cap / 7.0 * 2) / 2) : Weight;

    protected override Size MeasureOverride(Size availableSize) =>
        new(MechFont.Width(Text ?? "", Cap, EffectiveWeight), Cap);

    protected override void OnRender(DrawingContext dc)
    {
        if (string.IsNullOrEmpty(Text)) return;
        double w = MechFont.Width(Text, Cap, EffectiveWeight);
        double x = HorizontalAlignment switch
        {
            HorizontalAlignment.Center or HorizontalAlignment.Stretch => (ActualWidth - w) / 2,
            HorizontalAlignment.Right => ActualWidth - w,
            _ => 0,
        };
        double y = Math.Max(0, (ActualHeight - Cap) / 2);
        dc.DrawGeometry(null, MechFont.Pen(Foreground, EffectiveWeight), MechFont.Build(Text, Math.Round(x), Math.Round(y), Cap, EffectiveWeight));
    }
}
