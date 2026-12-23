using System.IO;
using System.Windows;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using EPaperTags.Core.Registry;
using TagStudio.ViewModels;

namespace TagStudio.Tests;

/// <summary>
/// Tag Studio's view model driven as the window drives it (design pixels in, the rendered tag image out), with the
/// built-in tag list in memory: nothing is read from or written to %APPDATA%.
/// </summary>
public class EditorTests
{
    private static MainViewModel NewVm(params TagEntry[] extra)
    {
        var registry = TagRegistry.Parse("{ \"tags\": {} }");
        foreach (var e in TagRegistry.BuiltIn.Concat(extra))
        {
            registry.Set(e);
        }

        return new MainViewModel(registry)
        {
            Ask = (_, _, b) => b is MessageBoxButton.YesNo or MessageBoxButton.YesNoCancel ? MessageBoxResult.No : MessageBoxResult.OK,
        };
    }

    private static void Drag(MainViewModel vm, double x0, double y0, double x1, double y1, Handle h = Handle.None, bool shift = false)
    {
        vm.PointerDown(x0, y0, h, shift);
        vm.PointerMove((x0 + x1) / 2, (y0 + y1) / 2, shift);
        vm.PointerMove(x1, y1, shift);
        vm.PointerUp(x1, y1);
    }

    private static PropertyRow Row(MainViewModel vm, string key) => vm.Rows.Single(r => r.Key == key);

    [Fact]
    public void Starts_with_an_empty_design_for_the_first_tag()
    {
        var vm = NewVm();
        Assert.Equal("NEMR92943940", vm.SelectedTag?.Name);
        Assert.Equal((296, 128), (vm.Design.Width, vm.Design.Height));
        Assert.True(vm.HasRed);
        Assert.Empty(vm.Design.Elements);
        Assert.Equal("name", vm.Rows[0].Key);
        Assert.All(vm.Rendered.Pixels, p => Assert.Equal(Ink.White, p));
    }

    [Fact]
    public void The_rect_tool_draws_a_box_in_the_ink_and_undo_takes_it_back()
    {
        var vm = NewVm();
        vm.Tool = Tool.Rect;
        Drag(vm, 10.4, 10.7, 50.2, 40.9);
        var r = Assert.IsType<RectElement>(Assert.Single(vm.Design.Elements));
        Assert.Equal((10, 10, 41, 31), (r.X, r.Y, r.W, r.H));
        Assert.Equal(Paint.Black, r.Stroke);
        Assert.Same(r, vm.Selected);
        Assert.Equal(Ink.Black, vm.Rendered[10, 10]);
        Assert.Equal(Ink.White, vm.Rendered[30, 25]);
        Assert.True(vm.Dirty);

        vm.UndoCommand.Execute(null);
        Assert.Empty(vm.Design.Elements);
        vm.RedoCommand.Execute(null);
        Assert.Single(vm.Design.Elements);
    }

    [Fact]
    public void A_click_with_the_text_tool_makes_a_default_box_and_asks_for_the_text()
    {
        var vm = NewVm();
        bool asked = false;
        vm.FocusTextRequested += () => asked = true;
        vm.Tool = Tool.Text;
        vm.PointerDown(5, 5, Handle.None, false);
        vm.PointerUp(5, 5);
        var t = Assert.IsType<TextElement>(Assert.Single(vm.Design.Elements));
        Assert.Equal((5, 5, 140, 26), (t.X, t.Y, t.W, t.H));
        Assert.True(asked);
        Assert.Equal(Tool.Select, vm.Tool);
        Assert.Contains(vm.Rows, r => r.Key == "text" && r.IsMultiText);
    }

    [Fact]
    public void Property_rows_edit_the_selection_and_reject_what_does_not_parse()
    {
        var vm = NewVm();
        vm.Tool = Tool.Text;
        Drag(vm, 4, 4, 200, 40);
        var t = (TextElement)vm.Design.Elements[0];

        Row(vm, "text").Text = "HELLO {who}";
        Assert.Equal("HELLO {who}", t.Text);
        var value = Assert.Single(vm.ValueRows);
        Assert.Equal("who", value.Key);

        value.Value = "WORLD";
        Assert.Equal("WORLD", vm.Design.Values["who"]);

        Row(vm, "x").Text = "abc";
        Assert.True(Row(vm, "x").Invalid);
        Assert.Equal(4, t.X);
        Row(vm, "x").Text = "12";
        Assert.False(Row(vm, "x").Invalid);
        Assert.Equal(12, t.X);

        Row(vm, "color").Choice = "red";
        Assert.Equal(Paint.Red, t.Color);
        Assert.Contains(Ink.Red, vm.Rendered.Pixels);

        Row(vm, "bold").Flag = false;
        Assert.False(t.Bold);
    }

    [Fact]
    public void The_design_rows_edit_the_design_when_nothing_is_selected()
    {
        var vm = NewVm();
        Row(vm, "width").Text = "200";
        Assert.Equal(200, vm.Design.Width);
        Assert.Equal(200, vm.Rendered.Width);
        Row(vm, "background").Choice = "black";
        Assert.Equal(Paint.Black, vm.Design.Background);
        Assert.All(vm.Rendered.Pixels, p => Assert.Equal(Ink.Black, p));
        Assert.Contains("200×128", vm.SizeHint);
    }

    [Fact]
    public void Nudges_in_a_row_make_one_undo_step()
    {
        var vm = NewVm();
        vm.Tool = Tool.Rect;
        Drag(vm, 10, 10, 30, 30);
        var r = (RectElement)vm.Selected!;
        vm.Nudge(1, 0);
        vm.Nudge(1, 0);
        vm.Nudge(0, 8);
        Assert.Equal((12, 18), (r.X, r.Y));
        Assert.Equal("12", Row(vm, "x").Text);
        vm.UndoCommand.Execute(null);
        var back = (RectElement)vm.Design.Elements[0];
        Assert.Equal((10, 10), (back.X, back.Y));
    }

    [Fact]
    public void The_select_tool_moves_and_resizes()
    {
        var vm = NewVm();
        vm.Tool = Tool.Rect;
        Drag(vm, 10, 10, 49, 29); // 40 × 20
        vm.Tool = Tool.Select;
        vm.Selected = null;

        Drag(vm, 20, 20, 25, 22);
        var r = (RectElement)vm.Selected!;
        Assert.Equal((15, 12, 40, 20), (r.X, r.Y, r.W, r.H));

        Drag(vm, 55, 32, 65, 37, Handle.BottomRight);
        Assert.Equal((15, 12, 50, 25), (r.X, r.Y, r.W, r.H));

        Drag(vm, 15, 12, 30, 12, Handle.Left);
        Assert.Equal((30, 12, 35, 25), (r.X, r.Y, r.W, r.H));
    }

    [Fact]
    public void Lines_snap_to_45_degrees_with_shift()
    {
        var vm = NewVm();
        vm.Tool = Tool.Line;
        Drag(vm, 10, 10, 40, 37, shift: true);
        var l = Assert.IsType<LineElement>(vm.Design.Elements[0]);
        Assert.Equal((10, 10, 40, 40), (l.X1, l.Y1, l.X2, l.Y2));

        vm.Tool = Tool.Line;
        Drag(vm, 10, 60, 80, 63, shift: true);
        var h = (LineElement)vm.Design.Elements[1];
        Assert.Equal((60, 60), (h.Y1, h.Y2));
    }

    [Fact]
    public void The_pen_paints_into_one_paint_layer_and_the_eraser_takes_it_off()
    {
        var vm = NewVm();
        vm.CurrentInk = Ink.Red;
        vm.Tool = Tool.Pen;
        vm.PenSize = 3;
        Drag(vm, 100, 60, 110, 60);
        var layer = Assert.IsType<BitmapElement>(Assert.Single(vm.Design.Elements));
        Assert.Equal(MainViewModel.PaintId, layer.Id);
        Assert.Equal((0, 0, 296, 128), (layer.X, layer.Y, layer.W, layer.H));
        Assert.Equal(Ink.Red, vm.Rendered[105, 60]);
        Assert.Equal(Ink.Red, vm.Rendered[105, 61]);
        Assert.Equal(Ink.White, vm.Rendered[105, 63]);

        vm.Tool = Tool.Eraser;
        vm.PenSize = 8;
        Drag(vm, 98, 60, 112, 60);
        Assert.Equal(Ink.White, vm.Rendered[105, 60]);
        Assert.Single(vm.Design.Elements);

        vm.ClearPaintCommand.Execute(null);
        Assert.Empty(vm.Design.Elements);
    }

    [Fact]
    public void Fill_fills_the_area_under_the_click_and_stops_at_other_colours()
    {
        var vm = NewVm();
        vm.Tool = Tool.Rect;
        Drag(vm, 10, 10, 50, 40); // a black frame
        vm.CurrentInk = Ink.Red;
        vm.Tool = Tool.Fill;
        vm.PointerDown(30, 25, Handle.None, false);
        vm.PointerUp(30, 25);
        Assert.Equal(Ink.Red, vm.Rendered[30, 25]);
        Assert.Equal(Ink.Black, vm.Rendered[10, 10]);
        Assert.Equal(Ink.White, vm.Rendered[5, 5]);
        Assert.Equal(Ink.White, vm.Rendered[200, 100]);
    }

    [Fact]
    public void Element_commands_duplicate_reorder_lock_hide_and_delete()
    {
        var vm = NewVm();
        vm.Tool = Tool.Rect;
        Drag(vm, 10, 10, 30, 30);
        vm.DuplicateCommand.Execute(null);
        Assert.Equal(2, vm.Design.Elements.Count);
        var copy = (RectElement)vm.Selected!;
        Assert.Equal((18, 18), (copy.X, copy.Y));
        Assert.Same(copy, vm.Design.Elements[1]);
        Assert.Same(copy, vm.ElementRows[0].Element); // the top of the list is drawn last

        vm.MoveDownCommand.Execute(null);
        Assert.Same(copy, vm.Design.Elements[0]);

        vm.ToggleLockCommand.Execute(null);
        Assert.True(copy.Locked);
        Assert.NotSame(copy, vm.HitTest(20, 20));

        vm.ToggleHiddenCommand.Execute(null);
        Assert.True(vm.IsHidden(copy));

        vm.DeleteCommand.Execute(null);
        Assert.Single(vm.Design.Elements);
        Assert.DoesNotContain(copy, vm.Design.Elements);
    }

    [Fact]
    public void The_tag_without_red_draws_red_as_black_and_fit_to_tag_scales_the_design()
    {
        var vm = NewVm();
        vm.Tool = Tool.Rect;
        Drag(vm, 0, 0, 295, 127);
        ((RectElement)vm.Selected!).Fill = Paint.Red;
        vm.Render();
        Assert.Equal(Ink.Red, vm.Rendered[100, 60]);

        vm.SelectedTag = vm.TagChoices.Single(c => c.Name == "NEMR92129491"); // tag B, 2.1" 250 × 122 seen
        var p = vm.Profile!;
        Assert.NotEqual("", vm.SizeHint);
        vm.FitToTagCommand.Execute(null);
        Assert.Equal((p.Width, p.VisibleHeight), (vm.Design.Width, vm.Design.Height));
        Assert.Equal("", vm.SizeHint);
    }

    [Fact]
    public void Yellow_paints_yellow_on_a_poshiji_tag_and_red_on_tag_a()
    {
        var vm = NewVm(new TagEntry("37391610591C", "PSJ-213", "PSJ-213"));
        vm.SelectedTag = vm.TagChoices.Single(c => c.Name == "37391610591C");
        Assert.True(vm.HasYellow);
        Assert.Contains("BWRY", vm.CanvasCaption);

        vm.CurrentInk = Ink.Yellow;
        Assert.True(vm.InkYellow);
        Assert.False(vm.InkRed);
        vm.Tool = Tool.Pen;
        vm.PenSize = 3;
        Drag(vm, 100, 60, 110, 60);
        Assert.Equal(Ink.Yellow, vm.Rendered[105, 60]);
        var layer = Assert.IsType<BitmapElement>(Assert.Single(vm.Design.Elements));
        Assert.Equal(BitmapElement.Yellow, layer[105, 60]);

        vm.SelectedTag = vm.TagChoices.Single(c => c.Name == "NEMR92943940"); // tag A: no yellow
        Assert.False(vm.HasYellow);
        Assert.Equal(Ink.Red, vm.Rendered[105, 60]);
        Assert.Equal(BitmapElement.Yellow, layer[105, 60]);
    }

    [Fact]
    public void Opening_a_template_lists_its_elements_and_values()
    {
        var vm = NewVm();
        vm.OpenFile(Path.Combine(AppContext.BaseDirectory, "templates", "status.eptag"));
        Assert.Equal("status.eptag", vm.FileName);
        Assert.Equal(12, vm.ElementRows.Count);
        Assert.Contains(vm.ValueRows, v => v.Key == "percent" && v.Value == "47");
        Assert.False(vm.Dirty);
        Assert.Contains(Ink.Red, vm.Rendered.Pixels);
    }

    [Fact]
    public void Imported_pictures_are_kept_as_png_of_at_most_1024_px()
    {
        var vm = NewVm();
        var big = RgbaImage.Filled(2048, 512, new Rgb(200, 30, 30));
        var notPng = new byte[] { 0xFF, 0xD8, 0xFF, 0xE0 }; // a JPEG header: the file itself is not kept
        vm.AddImage(notPng, big, null, "photo", "photo.jpg");
        var im = Assert.IsType<ImageElement>(vm.Selected);
        Assert.True(PngCodec.IsPng(im.Source));
        var kept = PngCodec.Decode(im.Source);
        Assert.Equal((1024, 256), (kept.Width, kept.Height));
        Assert.Equal(new Rgb(200, 30, 30), kept.GetPixel(500, 100));
        Assert.Contains(Ink.Red, vm.Rendered.Pixels);

        var small = RgbaImage.Filled(64, 48, Rgb.Black);
        byte[] png = PngCodec.Encode(small);
        vm.AddImage(png, small, (0, 0, 64, 48), "small", "small.png");
        Assert.Same(png, ((ImageElement)vm.Selected!).Source);
    }

    [Fact]
    public async Task A_send_to_the_simulated_tag_runs_the_whole_protocol()
    {
        var vm = NewVm();
        vm.OpenFile(Path.Combine(AppContext.BaseDirectory, "templates", "badge.eptag"));
        vm.Simulate = true;
        vm.LogPackets = true;
        await vm.SendCommand.ExecuteAsync(null);
        Assert.Equal(LinkState.Ok, vm.Link);
        Assert.StartsWith("Sent to the simulated tag.", vm.StatusText);
        Assert.Contains(vm.LogLines, l => l.Kind == "packet" && l.Text.Contains("05 08", StringComparison.Ordinal));
        Assert.False(vm.Busy);
    }

    [Fact]
    public void The_tag_list_editor_validates_and_adds_a_tag_in_memory()
    {
        var vm = NewVm();
        vm.NewTagCommand.Execute(null);
        vm.EditName = "NEMR11223344";
        vm.EditType = "nonsense";
        string? message = null;
        vm.Ask = (text, _, _) =>
        {
            message = text;
            return MessageBoxResult.OK;
        };
        vm.SaveTagCommand.Execute(null);
        Assert.Contains("not a type", message);
        Assert.DoesNotContain(vm.TagChoices, c => c.Name == "NEMR11223344");

        vm.EditType = "410B";
        vm.EditShift = "-2";
        vm.SaveTagCommand.Execute(null);
        var choice = Assert.Single(vm.TagChoices, c => c.Name == "NEMR11223344");
        Assert.Same(choice, vm.SelectedTag);
        Assert.Equal(-2, choice.Entry!.Shift);
        Assert.False(vm.HasRed && choice.Profile is null);
    }
}
