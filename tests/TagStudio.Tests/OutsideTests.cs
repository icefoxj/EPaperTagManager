using System.Windows;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Registry;
using TagStudio.ViewModels;

namespace TagStudio.Tests;

/// <summary>
/// Gestures that start or end outside the drawing (the tag body around it, or beyond): the canvas passes design
/// coordinates that are negative or past the width and height (2026-12-02: a rectangle drawn outside crashed).
/// </summary>
public class OutsideTests
{
    private static MainViewModel NewVm()
    {
        var registry = TagRegistry.Parse("{ \"tags\": {} }");
        foreach (var e in TagRegistry.BuiltIn)
        {
            registry.Set(e);
        }

        return new MainViewModel(registry)
        {
            Ask = (_, _, b) => b is MessageBoxButton.YesNo or MessageBoxButton.YesNoCancel ? MessageBoxResult.No : MessageBoxResult.OK,
        };
    }

    private static void Drag(MainViewModel vm, double x0, double y0, double x1, double y1)
    {
        vm.PointerDown(x0, y0, Handle.None, false);
        vm.PointerMove((x0 + x1) / 2, (y0 + y1) / 2, false);
        vm.PointerMove(x1, y1, false);
        vm.PointerUp(x1, y1);
    }

    public static TheoryData<string, double, double, double, double> Gestures() => new()
    {
        { "left of the drawing", -30, 20, -5, 60 },
        { "above", 40, -25, 90, -3 },
        { "right of the drawing", 310, 20, 340, 60 },
        { "below", 40, 140, 90, 170 },
        { "click outside, top left", -10, -10, -10, -10 },
        { "click outside, bottom right", 320, 150, 320, 150 },
        { "from outside into the drawing", -20, -20, 50, 50 },
        { "across the whole drawing", -20, -20, 330, 160 },
    };

    [Theory]
    [MemberData(nameof(Gestures))]
    public void Shapes_started_outside_the_drawing_do_not_throw(string where, double x0, double y0, double x1, double y1)
    {
        foreach (var tool in new[] { Tool.Rect, Tool.Ellipse, Tool.Text, Tool.Line, Tool.Pen, Tool.Eraser, Tool.Fill, Tool.Select })
        {
            var vm = NewVm();
            vm.Tool = tool;
            var ex = Record.Exception(() => Drag(vm, x0, y0, x1, y1));
            Assert.True(ex is null, $"{tool}, {where}: {ex}");
            Assert.Equal(296, vm.Rendered.Width);
        }
    }

    /// <summary>The crash reported on 2026-12-02: a shape tool selects its new element at the press, and the drag
    /// refreshed the PROPERTIES rows of the previous selection with it (a rectangle's CUT row read an ellipse).</summary>
    [Fact]
    public void A_shape_of_another_kind_can_be_drawn_while_one_is_selected()
    {
        var tools = new[] { Tool.Rect, Tool.Ellipse, Tool.Text, Tool.Line };
        foreach (var first in tools)
        {
            foreach (var second in tools)
            {
                var vm = NewVm();
                vm.Tool = first;
                Drag(vm, 10, 10, 60, 40);
                Assert.NotNull(vm.Selected);
                vm.Tool = second;
                var ex = Record.Exception(() => Drag(vm, 80, 20, 150, 70));
                Assert.True(ex is null, $"{first} then {second}: {ex}");
                Assert.Equal(2, vm.Design.Elements.Count);
                Assert.Same(vm.Design.Elements[1], vm.Selected);

                // the rows are the new element's, and editing one changes that element
                var x = vm.Rows.FirstOrDefault(r => r.Key is "x" or "x1");
                Assert.NotNull(x);
                x!.Text = "33";
                int bx = vm.Design.Elements[1] switch { BoxElement b => b.X, LineElement l => l.X1, _ => -1 };
                Assert.Equal(33, bx);
            }
        }
    }

    [Fact]
    public void A_text_clicked_past_the_right_edge_gets_a_positive_width()
    {
        var vm = NewVm();
        vm.Tool = Tool.Text;
        Drag(vm, 320, 40, 320, 40);
        var t = Assert.IsType<TextElement>(Assert.Single(vm.Design.Elements));
        Assert.True(t.W > 0, $"W = {t.W}");
    }
}
