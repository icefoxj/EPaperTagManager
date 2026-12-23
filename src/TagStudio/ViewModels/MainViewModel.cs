using System.Collections.ObjectModel;
using System.IO;
using System.Runtime.CompilerServices;
using System.Windows;
using System.Windows.Input;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using EPaperTags.Core.Registry;
using EPaperTags.Core.Rendering;
using EPaperTags.Windows.Imaging;
using Microsoft.Win32;

namespace TagStudio.ViewModels;

/// <summary>
/// Tag Studio's state: the open design and its rendering, the editor (tools, selection, undo), the tags and the
/// sends. Split in partial files: this one (document, files, undo, rendering), .Editor (tools and canvas
/// gestures), .Properties (the PROPERTIES and VALUES panels) and .Tags (tags, scan, send, log).
/// </summary>
public sealed partial class MainViewModel : ObservableObject
{
    public const string FileFilter = "Tag designs (*.eptag)|*.eptag|All files|*.*";
    public const string ImageFilter = "Pictures|*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff;*.webp|All files|*.*";

    private Design _design = new(296, 128) { Name = "Untitled" };
    private string? _filePath;
    private bool _dirty;
    private string _tab = "design";

    private readonly List<Snapshot> _undo = [];
    private readonly List<Snapshot> _redo = [];
    private string? _coalesceKey;
    private DateTime _coalesceTime;

    private readonly CachingDecoder _decoder = new();

    /// <summary>The design's rendering (what the tag will show), redrawn after each change.</summary>
    public TagBitmap Rendered { get; private set; } = new(296, 128);

    /// <summary>Raised after every re-render or selection change: the canvas redraws.</summary>
    public event Action? CanvasChanged;

    /// <summary>Asks the view to put the keyboard focus in the text property (after the TEXT tool made a box).</summary>
    public event Action? FocusTextRequested;

    /// <summary>Messages for the user (errors, confirmations): the view shows a dialog.</summary>
    public Func<string, string, MessageBoxButton, MessageBoxResult> Ask { get; set; } =
        (text, title, buttons) => MessageBox.Show(text, title, buttons);

    public bool IsScreenshot { get; set; }

    /// <param name="registry">The tag list; null reads the user's (%APPDATA%\EPaperTags\tags.json).</param>
    public MainViewModel(TagRegistry? registry = null)
    {
        NewCommand = new RelayCommand(() => IsNewMenuOpen = true);
        NewFromCommand = new RelayCommand<string>(NewFrom);
        OpenCommand = new RelayCommand(Open);
        SaveCommand = new RelayCommand(() => Save(false));
        SaveAsCommand = new RelayCommand(() => Save(true));
        ImportImageCommand = new RelayCommand(() => ImportImage(null));
        ExportPngCommand = new RelayCommand(ExportPng);
        UndoCommand = new RelayCommand(Undo, () => _undo.Count > 0);
        RedoCommand = new RelayCommand(Redo, () => _redo.Count > 0);
        FitToTagCommand = new RelayCommand(FitToTag);
        InitEditor();
        InitTags(registry);
        LoadDesign(_design, null);
    }

    // ---------------------------------------------------------------- commands

    public RelayCommand NewCommand { get; }
    public RelayCommand<string> NewFromCommand { get; }
    public RelayCommand OpenCommand { get; }
    public RelayCommand SaveCommand { get; }
    public RelayCommand SaveAsCommand { get; }
    public RelayCommand ImportImageCommand { get; }
    public RelayCommand ExportPngCommand { get; }
    public RelayCommand UndoCommand { get; }
    public RelayCommand RedoCommand { get; }
    public RelayCommand FitToTagCommand { get; }

    private bool _newMenuOpen;

    public bool IsNewMenuOpen
    {
        get => _newMenuOpen;
        set => SetProperty(ref _newMenuOpen, value);
    }

    public static IReadOnlyList<string> TemplateNames { get; } = ["blank", .. Templates.Names];

    // ---------------------------------------------------------------- tabs

    public string Tab
    {
        get => _tab;
        set
        {
            if (SetProperty(ref _tab, value))
            {
                OnPropertyChanged(nameof(TabDesignOn));
                OnPropertyChanged(nameof(TabTagsOn));
                OnPropertyChanged(nameof(TabLogOn));
                if (value == "tags")
                {
                    RefreshTestPattern();
                }
            }
        }
    }

    public bool TabDesignOn
    {
        get => _tab == "design";
        set { if (value) Tab = "design"; }
    }

    public bool TabTagsOn
    {
        get => _tab == "tags";
        set { if (value) Tab = "tags"; }
    }

    public bool TabLogOn
    {
        get => _tab == "log";
        set { if (value) Tab = "log"; }
    }

    // ---------------------------------------------------------------- document

    public Design Design => _design;

    public string FileName => _filePath is null ? "untitled.eptag" : Path.GetFileName(_filePath);

    public string DocumentText => $"{FileName}{(_dirty ? " *" : "")}  ·  {_design.Width}×{_design.Height}  ·  " +
                                  $"{_design.Elements.Count} element{(_design.Elements.Count == 1 ? "" : "s")}";

    public bool Dirty
    {
        get => _dirty;
        private set
        {
            if (SetProperty(ref _dirty, value))
            {
                OnPropertyChanged(nameof(DocumentText));
            }
        }
    }

    /// <summary>Replaces the open design (new, open, template).</summary>
    private void LoadDesign(Design d, string? path)
    {
        _design = d;
        _filePath = path;
        _undo.Clear();
        _redo.Clear();
        _hidden.Clear();
        Selected = null;
        Dirty = false;
        foreach (string w in d.Warnings)
        {
            AddLog("warn", w);
        }

        OnPropertyChanged(nameof(Design));
        OnPropertyChanged(nameof(FileName));
        UpdateCommands();
        Changed(structure: true);
    }

    /// <summary>After any change to the design: render, refresh the lists, mark dirty.</summary>
    private void Changed(bool structure = false, bool dirty = false)
    {
        if (dirty)
        {
            Dirty = true;
        }

        Render();
        if (structure)
        {
            RefreshElements();
            RefreshValues();
            if (Selected is null && (Rows.Count == 0 || Rows[0].Key != "name"))
            {
                BuildRows();
            }
            else
            {
                RefreshRowValues();
            }
        }
        else
        {
            RefreshElementLabels();
        }

        OnPropertyChanged(nameof(DocumentText));
        OnPropertyChanged(nameof(SizeHint));
        OnPropertyChanged(nameof(CanvasCaption));
    }

    /// <summary>Draws the design as the selected tag shows it (a colour the tag lacks as its other colour, or black).</summary>
    public void Render()
    {
        var options = new RenderOptions { Red = HasRed, Yellow = HasYellow, Decoder = _decoder, Warn = w => AddLog("warn", w) };
        var canvas = new Canvas(_design.Width, _design.Height, _design.Background.ToInk() ?? Ink.White, HasRed, HasYellow);
        foreach (var e in _design.Elements)
        {
            if (!_hidden.Contains(e))
            {
                DesignRenderer.Draw(canvas, e, _design, null, options);
            }
        }

        Rendered = canvas.Bitmap;
        CanvasChanged?.Invoke();
    }

    public void Redraw() => CanvasChanged?.Invoke();

    // ---------------------------------------------------------------- undo (JSON snapshots)

    private sealed record Snapshot(string Json, int Selected, int[] Hidden);

    private Snapshot Take() => new(DesignJson.Write(_design), Selected is null ? -1 : _design.Elements.IndexOf(Selected),
        [.. _hidden.Select(e => _design.Elements.IndexOf(e)).Where(i => i >= 0)]);

    /// <summary>
    /// Saves the state before a change. Changes with the same <paramref name="coalesce"/> key within 1.5 s (typing
    /// in a field, nudging with the arrows) make one undo step.
    /// </summary>
    public void PushUndo(string? coalesce = null)
    {
        var now = DateTime.UtcNow;
        if (coalesce is not null && coalesce == _coalesceKey && now - _coalesceTime < TimeSpan.FromSeconds(1.5) && _undo.Count > 0)
        {
            _coalesceTime = now;
            return;
        }

        _coalesceKey = coalesce;
        _coalesceTime = now;
        _undo.Add(Take());
        if (_undo.Count > 200)
        {
            _undo.RemoveAt(0);
        }

        _redo.Clear();
        UpdateCommands();
    }

    private void Restore(Snapshot s)
    {
        var d = DesignJson.Parse(s.Json);
        _design = d;
        _hidden.Clear();
        foreach (int i in s.Hidden)
        {
            if (i < d.Elements.Count)
            {
                _hidden.Add(d.Elements[i]);
            }
        }

        _coalesceKey = null;
        Selected = s.Selected >= 0 && s.Selected < d.Elements.Count ? d.Elements[s.Selected] : null;
        Dirty = true;
        OnPropertyChanged(nameof(Design));
        Changed(structure: true);
        BuildRows();
    }

    private void Undo()
    {
        if (_undo.Count == 0)
        {
            return;
        }

        _redo.Add(Take());
        var s = _undo[^1];
        _undo.RemoveAt(_undo.Count - 1);
        Restore(s);
        UpdateCommands();
    }

    private void Redo()
    {
        if (_redo.Count == 0)
        {
            return;
        }

        _undo.Add(Take());
        var s = _redo[^1];
        _redo.RemoveAt(_redo.Count - 1);
        Restore(s);
        UpdateCommands();
    }

    private void UpdateCommands()
    {
        UndoCommand.NotifyCanExecuteChanged();
        RedoCommand.NotifyCanExecuteChanged();
    }

    // ---------------------------------------------------------------- files

    /// <summary>Asks to save unsaved changes; false = the user cancelled.</summary>
    public bool ConfirmDiscard()
    {
        if (!_dirty || IsScreenshot)
        {
            return true;
        }

        var r = Ask($"Save the changes to {FileName}?", "ET-01 Tag Studio", MessageBoxButton.YesNoCancel);
        return r switch
        {
            MessageBoxResult.Yes => Save(false),
            MessageBoxResult.No => true,
            _ => false,
        };
    }

    private void NewFrom(string? template)
    {
        IsNewMenuOpen = false;
        if (!ConfirmDiscard())
        {
            return;
        }

        var (w, h) = TagSize();
        Design d;
        if (template is null or "blank")
        {
            d = new Design(w, h) { Name = "Untitled" };
        }
        else
        {
            d = Templates.Load(template);
            if (d.Width != w || d.Height != h)
            {
                d = d.ScaleTo(w, h);
            }
        }

        d.Tag = SelectedTag?.Name ?? "";
        LoadDesign(d, null);
        AddLog("info", $"New design {(template is null or "blank" ? "" : $"from the {template} template ")}at {w}×{h}.");
    }

    /// <summary>The drawing size for the selected tag: its width × visible rows (296 × 128 when none is picked).</summary>
    private (int W, int H) TagSize() => Profile is { } p ? (p.Width, p.VisibleHeight) : (296, 128);

    private void Open()
    {
        if (!ConfirmDiscard())
        {
            return;
        }

        var dlg = new OpenFileDialog { Filter = FileFilter, Title = "Open a design" };
        if (dlg.ShowDialog() == true)
        {
            OpenFile(dlg.FileName);
        }
    }

    public void OpenFile(string path)
    {
        try
        {
            var d = DesignJson.Load(path);
            LoadDesign(d, path);
            AddLog("info", $"Opened {path}.");
            if (d.Tag.Length > 0 && TagChoices.FirstOrDefault(c => string.Equals(c.Name, d.Tag, StringComparison.OrdinalIgnoreCase)) is { } t)
            {
                SelectedTag = t;
            }
        }
        catch (Exception ex) when (ex is IOException or DesignFormatException or UnauthorizedAccessException)
        {
            AddLog("error", ex.Message);
            Ask($"Could not open {path}:\n{ex.Message}", "Open", MessageBoxButton.OK);
        }
    }

    private bool Save(bool saveAs)
    {
        string? path = _filePath;
        if (saveAs || path is null)
        {
            var dlg = new SaveFileDialog
            {
                Filter = FileFilter,
                Title = "Save the design",
                FileName = _filePath is null ? (string.IsNullOrWhiteSpace(_design.Name) ? "design" : Safe(_design.Name)) + ".eptag" : Path.GetFileName(_filePath),
            };
            if (dlg.ShowDialog() != true)
            {
                return false;
            }

            path = dlg.FileName;
        }

        try
        {
            DesignJson.Save(_design, path);
            _filePath = path;
            Dirty = false;
            OnPropertyChanged(nameof(FileName));
            OnPropertyChanged(nameof(DocumentText));
            AddLog("info", $"Saved {path}.");
            return true;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            AddLog("error", ex.Message);
            Ask($"Could not save {path}:\n{ex.Message}", "Save", MessageBoxButton.OK);
            return false;
        }
    }

    private static string Safe(string name) => string.Concat(name.Select(c => Path.GetInvalidFileNameChars().Contains(c) ? '_' : c));

    private void ExportPng()
    {
        var dlg = new SaveFileDialog
        {
            Filter = "PNG image (*.png)|*.png",
            Title = "Export the tag image",
            FileName = Path.ChangeExtension(FileName, ".png"),
        };
        if (dlg.ShowDialog() != true)
        {
            return;
        }

        PngCodec.Save(Rendered.ToRgba(), dlg.FileName);
        AddLog("info", $"Exported {dlg.FileName} ({Rendered.Width}×{Rendered.Height}, white, black and red pixels).");
    }

    /// <summary>Adds a picture as an image element: in <paramref name="box"/>, or fitted to the whole drawing.</summary>
    public void ImportImage((int X, int Y, int W, int H)? box)
    {
        var dlg = new OpenFileDialog { Filter = ImageFilter, Title = "Import a picture" };
        if (dlg.ShowDialog() != true)
        {
            return;
        }

        byte[] file;
        RgbaImage picture;
        try
        {
            file = File.ReadAllBytes(dlg.FileName);
            picture = _decoder.Decode(file) ?? throw new InvalidDataException("Windows cannot decode this file as a picture.");
        }
        catch (Exception ex) when (ex is IOException or InvalidDataException or UnauthorizedAccessException)
        {
            Ask($"Could not import {dlg.FileName}:\n{ex.Message}", "Import", MessageBoxButton.OK);
            return;
        }

        AddImage(file, picture, box, Path.GetFileNameWithoutExtension(dlg.FileName), dlg.FileName);
    }

    /// <summary>
    /// Adds a decoded picture as an image element. It is kept as PNG, at most 1024 px a side (§5): only PNG decodes
    /// to the same pixels in the C++ library, so the design looks the same on the CardputerZero.
    /// </summary>
    public void AddImage(byte[] file, RgbaImage picture, (int X, int Y, int W, int H)? box, string id, string from)
    {
        byte[] source = PictureFile.IsDesignReady(file, picture) ? file : PictureFile.ToDesignPng(picture);
        var (x, y, w, h) = box ?? (0, 0, _design.Width, _design.Height);
        PushUndo();
        var e = new ImageElement { X = x, Y = y, W = w, H = h, Source = source, Id = id };
        _design.Elements.Add(e);
        Selected = e;
        Changed(structure: true, dirty: true);
        AddLog("info", $"Imported {from} ({picture.Width}×{picture.Height}) as an image element" +
                       (source == file ? "." : $", kept as PNG ({source.Length / 1024.0:0.#} KiB)."));
    }

    /// <summary>Scales the design to the selected tag's drawing size.</summary>
    private void FitToTag()
    {
        var (w, h) = TagSize();
        if (w == _design.Width && h == _design.Height)
        {
            return;
        }

        PushUndo();
        int sel = Selected is null ? -1 : _design.Elements.IndexOf(Selected);
        var d = _design.ScaleTo(w, h);
        _design.Width = d.Width;
        _design.Height = d.Height;
        _design.Elements.Clear();
        _design.Elements.AddRange(d.Elements);
        _hidden.Clear();
        Selected = sel >= 0 ? _design.Elements[sel] : null;
        Changed(structure: true, dirty: true);
        AddLog("info", $"Scaled the design to {w}×{h}.");
    }

    /// <summary>Whether the design size matches the tag, and what a send does when it does not.</summary>
    public string SizeHint
    {
        get
        {
            if (Profile is not { } p)
            {
                return "";
            }

            if (_design.Width == p.Width && (_design.Height == p.VisibleHeight || _design.Height == p.Height))
            {
                return "";
            }

            return $"design {_design.Width}×{_design.Height} → sent scaled to {p.Width}×{p.VisibleHeight}";
        }
    }

    // ---------------------------------------------------------------- helpers

    private bool SetField<T>(ref T field, T value, [CallerMemberName] string? name = null) => SetProperty(ref field, value, name);

    /// <summary>Decodes each picture once (WIC), keyed by its byte array.</summary>
    private sealed class CachingDecoder : IImageDecoder
    {
        private readonly ConditionalWeakTable<byte[], RgbaImage?> _cache = [];

        public RgbaImage? Decode(byte[] file)
        {
            if (_cache.TryGetValue(file, out var img))
            {
                return img;
            }

            img = WicImageDecoder.Instance.Decode(file);
            _cache.AddOrUpdate(file, img);
            return img;
        }
    }

    public static bool IsTyping => Keyboard.FocusedElement is System.Windows.Controls.TextBox or System.Windows.Controls.ComboBox { IsEditable: true };
}
