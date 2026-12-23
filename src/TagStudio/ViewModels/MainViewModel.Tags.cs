using System.Collections.ObjectModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Text;
using System.Windows;
using CommunityToolkit.Mvvm.Input;
using EPaperTags.Core.Advertising;
using EPaperTags.Core.Codec;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Imaging;
using EPaperTags.Core.Protocol;
using EPaperTags.Core.Registry;
using EPaperTags.Core.Rendering;
using EPaperTags.Windows;
using EPaperTags.Windows.Bluetooth;

namespace TagStudio.ViewModels;

/// <summary>The BLE lamp in the title band.</summary>
public enum LinkState
{
    Idle,
    Busy,
    Ok,
    Fault,
}

public sealed partial class MainViewModel
{
    private TagClient _client = null!;
    private readonly Dictionary<ulong, FoundTag> _found = [];
    private TagChoice? _selectedTag;
    private FoundRow? _selectedFound;
    private CancellationTokenSource? _cts;
    private System.Windows.Threading.Dispatcher? _ui;

    private bool _busy;
    private string _statusText = "Ready.";
    private double _progress;
    private bool _progressOn;
    private LinkState _link = LinkState.Idle;
    private string _linkText = "BLE IDLE";
    private bool _simulate;
    private bool _logPackets;
    private TagBitmap? _testPattern;

    public ObservableCollection<TagChoice> TagChoices { get; } = [];
    public ObservableCollection<FoundRow> FoundRows { get; } = [];
    public ObservableCollection<LogLine> LogLines { get; } = [];

    public AsyncRelayCommand ScanCommand { get; private set; } = null!;
    public AsyncRelayCommand SendCommand { get; private set; } = null!;
    public AsyncRelayCommand SendTestPatternCommand { get; private set; } = null!;
    public RelayCommand CancelCommand { get; private set; } = null!;
    public RelayCommand SaveTagCommand { get; private set; } = null!;
    public RelayCommand RemoveTagCommand { get; private set; } = null!;
    public RelayCommand NewTagCommand { get; private set; } = null!;
    public RelayCommand UseFoundCommand { get; private set; } = null!;
    public RelayCommand OpenTagsFolderCommand { get; private set; } = null!;
    public RelayCommand ClearLogCommand { get; private set; } = null!;
    public RelayCommand CopyLogCommand { get; private set; } = null!;

    private void InitTags(TagRegistry? given)
    {
        // the application's dispatcher when the view model is made on its thread (the window), else none (tests: run
        // inline). Application.Current outlives its thread, so a view model made on another thread must not post to
        // it, and a pool thread's own dispatcher (made by any WPF object) never runs its queue.
        _ui = Application.Current?.Dispatcher is { } d && d.CheckAccess() ? d : null;
        TagRegistry registry;
        try
        {
            registry = given ?? TagRegistry.LoadDefault();
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or InvalidDataException or FormatException)
        {
            registry = TagRegistry.Parse("{ \"tags\": [] }");
            foreach (var e in TagRegistry.BuiltIn)
            {
                registry.Set(e);
            }

            AddLog("error", $"Could not read {TagRegistry.DefaultPath}: {ex.Message} The built-in list is used.");
        }

        _client = new TagClient(registry) { Decoder = _decoder };
        ScanCommand = new AsyncRelayCommand(ScanAsync, () => !Busy);
        SendCommand = new AsyncRelayCommand(() => SendAsync(false), () => !Busy);
        SendTestPatternCommand = new AsyncRelayCommand(() => SendAsync(true), () => !Busy);
        CancelCommand = new RelayCommand(() => _cts?.Cancel(), () => Busy);
        SaveTagCommand = new RelayCommand(SaveTag);
        RemoveTagCommand = new RelayCommand(RemoveTag);
        NewTagCommand = new RelayCommand(() => LoadEditor(null, null));
        UseFoundCommand = new RelayCommand(UseFound, () => _selectedFound is not null);
        OpenTagsFolderCommand = new RelayCommand(OpenTagsFolder);
        ClearLogCommand = new RelayCommand(LogLines.Clear);
        CopyLogCommand = new RelayCommand(CopyLog);

        BuildTagChoices(null);
        AddLog("info", registry.Path is null ? "Tag list: built in." : $"Tag list: {registry.Path} ({registry.Entries.Count} tags).");
    }

    // ---------------------------------------------------------------- tag choice and profile

    public TagChoice? SelectedTag
    {
        get => _selectedTag;
        set
        {
            if (SetProperty(ref _selectedTag, value))
            {
                OnPropertyChanged(nameof(Profile));
                OnPropertyChanged(nameof(HasRed));
                OnPropertyChanged(nameof(HasYellow));
                OnPropertyChanged(nameof(ProfileText));
                OnPropertyChanged(nameof(SizeHint));
                OnPropertyChanged(nameof(TagTitle));
                OnPropertyChanged(nameof(CanvasCaption));
                if (value is not null)
                {
                    LoadEditor(value.Entry, value.Found);
                }

                Render();
                RefreshTestPattern();
            }
        }
    }

    /// <summary>The selected tag's profile (null when its type is unknown).</summary>
    public TagProfile? Profile => _selectedTag?.Profile;

    /// <summary>Whether the selected tag shows red (else red is drawn in its other colour or black); true when none is picked.</summary>
    public bool HasRed => Profile?.HasRed ?? true;

    /// <summary>Whether the selected tag shows yellow (else yellow is drawn red, or black); true when none is picked.</summary>
    public bool HasYellow => Profile?.HasYellow ?? true;

    public string ProfileText => _selectedTag?.ProfileText ?? "no tag picked";

    public string TagTitle => _selectedTag is null ? "NO TAG" : _selectedTag.Name;

    /// <summary>The label on the drawn tag body: the drawing size and the tag's screen (mech font: plain letters).</summary>
    public string CanvasCaption => $"DRAWING {_design.Width}X{_design.Height}" +
                                   (Profile is { } p ? $"   TAG {p.Width}X{p.VisibleHeight} {p.ColorLetters}" : "   NO TAG");

    /// <summary>The tag list's entries, then the tags a scan found that are not in it.</summary>
    private void BuildTagChoices(string? select)
    {
        string? keep = select ?? _selectedTag?.Name;
        TagChoices.Clear();
        foreach (var e in _client.Registry.Entries)
        {
            var found = e.BluetoothAddress is ulong a && _found.TryGetValue(a, out var f) ? f
                : _found.Values.FirstOrDefault(t => string.Equals(t.Name, e.Name, StringComparison.OrdinalIgnoreCase));
            TagChoices.Add(MakeChoice(e.Name, e, found));
        }

        foreach (var t in _found.Values.OrderByDescending(t => t.Rssi))
        {
            if (TagChoices.Any(c => c.Found == t))
            {
                continue;
            }

            TagChoices.Add(MakeChoice(t.Name ?? TagAddress.Format(t.Address), null, t));
        }

        var pick = TagChoices.FirstOrDefault(c => string.Equals(c.Name, keep, StringComparison.OrdinalIgnoreCase)) ?? TagChoices.FirstOrDefault();
        _selectedTag = null; // the list was rebuilt: select again (re-renders with the new profile)
        SelectedTag = pick;
    }

    private static TagChoice MakeChoice(string name, TagEntry? entry, FoundTag? found)
    {
        try
        {
            var (profile, origin) = TagRegistry.ResolveProfile(entry, found?.AdvertisedType);
            return new TagChoice(name, entry, found, profile,
                $"{profile.Width}×{profile.VisibleHeight} {profile.ColorLetters}  ·  {origin}");
        }
        catch (Exception ex) when (ex is InvalidOperationException or ArgumentException)
        {
            return new TagChoice(name, entry, found, null, "type unknown: give it in the tag list (TAGS)");
        }
        catch (NotSupportedException ex)
        {
            return new TagChoice(name, entry, found, null, ex.Message);
        }
    }

    // ---------------------------------------------------------------- busy state

    public bool Busy
    {
        get => _busy;
        private set
        {
            if (SetProperty(ref _busy, value))
            {
                ScanCommand.NotifyCanExecuteChanged();
                SendCommand.NotifyCanExecuteChanged();
                SendTestPatternCommand.NotifyCanExecuteChanged();
                CancelCommand.NotifyCanExecuteChanged();
                OnPropertyChanged(nameof(NotBusy));
            }
        }
    }

    public bool NotBusy => !_busy;

    public string StatusText
    {
        get => _statusText;
        private set => SetProperty(ref _statusText, value);
    }

    /// <summary>0..1 while sending the parts.</summary>
    public double ProgressValue
    {
        get => _progress;
        private set => SetProperty(ref _progress, value);
    }

    public bool ProgressOn
    {
        get => _progressOn;
        private set => SetProperty(ref _progressOn, value);
    }

    public LinkState Link
    {
        get => _link;
        private set
        {
            if (SetProperty(ref _link, value))
            {
                OnPropertyChanged(nameof(LinkOn));
                OnPropertyChanged(nameof(LinkBrush));
            }
        }
    }

    public bool LinkOn => _link != LinkState.Idle;

    public System.Windows.Media.Brush LinkBrush => _link switch
    {
        LinkState.Busy => Controls.Theme.Yellow,
        LinkState.Ok => Controls.Theme.Green,
        LinkState.Fault => Controls.Theme.Red,
        _ => Controls.Theme.Dim,
    };

    public string LinkText
    {
        get => _linkText;
        private set => SetProperty(ref _linkText, value);
    }

    /// <summary>Send to a simulated tag (no Bluetooth): the protocol runs, the log shows the packets.</summary>
    public bool Simulate
    {
        get => _simulate;
        set
        {
            if (SetProperty(ref _simulate, value))
            {
                OnPropertyChanged(nameof(SendLabel));
            }
        }
    }

    public string SendLabel => _simulate ? "SEND (SIM)" : "SEND";

    /// <summary>Log every protocol packet in hexadecimal.</summary>
    public bool LogPackets
    {
        get => _logPackets;
        set => SetProperty(ref _logPackets, value);
    }

    // ---------------------------------------------------------------- scan

    private async Task ScanAsync()
    {
        Busy = true;
        Link = LinkState.Busy;
        LinkText = "BLE SCAN";
        StatusText = "Scanning for 10 s...";
        _cts = new CancellationTokenSource();
        try
        {
            var result = await _client.ScanAsync(TimeSpan.FromSeconds(10), _cts.Token, t => Post(() => OnFound(t)));
            foreach (var t in result.Tags)
            {
                OnFound(t);
            }

            BuildTagChoices(null);
            StatusText = $"Scan done: {result.Tags.Count} tag{(result.Tags.Count == 1 ? "" : "s")} among {result.DevicesSeen} Bluetooth devices.";
            AddLog("info", StatusText);
            Link = LinkState.Ok;
            LinkText = "BLE OK";
        }
        catch (OperationCanceledException)
        {
            BuildTagChoices(null);
            StatusText = "Scan stopped.";
            Link = LinkState.Idle;
            LinkText = "BLE IDLE";
        }
        catch (Exception ex)
        {
            Fail("Scan failed", ex);
        }
        finally
        {
            Busy = false;
            _cts.Dispose();
            _cts = null;
        }
    }

    private void OnFound(FoundTag t)
    {
        bool isNew = !_found.ContainsKey(t.Address);
        _found[t.Address] = t;
        var known = _client.Registry.Find(t.Name) ?? _client.Registry.FindByAddress(t.Address);
        string profile;
        try
        {
            var (p, _) = TagRegistry.ResolveProfile(known, t.AdvertisedType);
            profile = $"{p.Width}×{p.VisibleHeight} {p.ColorLetters}";
        }
        catch (Exception ex) when (ex is InvalidOperationException or ArgumentException)
        {
            profile = "type ?";
        }
        catch (NotSupportedException)
        {
            profile = "not supported";
        }

        var row = new FoundRow(t, profile, known is not null);
        int i = FoundRows.ToList().FindIndex(r => r.Tag.Address == t.Address);
        if (i >= 0)
        {
            FoundRows[i] = row;
        }
        else
        {
            FoundRows.Add(row);
        }

        if (isNew)
        {
            AddLog("info", $"Found {row.Name} at {row.Address}, {row.Rssi}, type {row.Type}, battery {row.Battery}.");
        }
    }

    public FoundRow? SelectedFound
    {
        get => _selectedFound;
        set
        {
            if (SetProperty(ref _selectedFound, value))
            {
                UseFoundCommand.NotifyCanExecuteChanged();
            }
        }
    }

    public bool HasFound => FoundRows.Count > 0;

    // ---------------------------------------------------------------- send

    private async Task SendAsync(bool testPattern)
    {
        if (_selectedTag is not { } tag)
        {
            Ask("Pick a tag first (the list next to SEND), or scan for tags.", "Send", MessageBoxButton.OK);
            return;
        }

        var design = _design.Clone(); // the send uses the design as it is now (every element, also the hidden ones)
        Func<TagProfile, TagBitmap> draw = testPattern
            ? p => DesignRenderer.RenderForProfile(QuickDesigns.TestPattern(p), p, null, _decoder, null)
            : p => DesignRenderer.RenderForProfile(design, p, null, _decoder, w => Post(() => AddLog("warn", w)));
        var options = new SendOptions
        {
            Simulate = _simulate,
            Address = tag.Entry is null && tag.Found is not null ? TagAddress.Format(tag.Found.Address) : null,
        };

        Busy = true;
        Link = LinkState.Busy;
        LinkText = _simulate ? "BLE SIM" : "BLE SEND";
        ProgressValue = 0;
        ProgressOn = true;
        _cts = new CancellationTokenSource();
        _client.Log = _logPackets ? s => Post(() => AddLog("packet", s)) : null;
        string what = testPattern ? "the test pattern" : $"\"{(string.IsNullOrWhiteSpace(design.Name) ? FileName : design.Name)}\"";
        AddLog("info", $"Sending {what} to {tag.Name}{(_simulate ? " (simulated tag)" : "")}.");
        var watch = Stopwatch.StartNew();
        try
        {
            var progress = new Progress<SendProgress>(p =>
            {
                StatusText = p.Message;
                if (p.PartCount > 0)
                {
                    ProgressValue = (p.Part + 1) / (double)p.PartCount;
                }

                if (p.Stage is not (SendStage.Sending or SendStage.Done) || p.IsResend)
                {
                    AddLog(p.IsResend ? "warn" : "info", p.Message);
                }
            });
            string target = tag.Entry?.Name ?? (tag.Found is { } f ? f.Name ?? TagAddress.Format(f.Address) : tag.Name);
            var result = await _client.SendAsync(target, draw, options, progress, _cts.Token);
            watch.Stop();
            ProgressValue = 1;
            string parts = result.Upload is { } u ? $"{u.PartCount} parts" + (u.Resends > 0 ? $", {u.Resends} resent" : "") : "";
            StatusText = (result.Closed == false
                ? "Sent, but Windows kept the link open: the tag refreshes when it closes."
                : _simulate ? "Sent to the simulated tag." : "Sent: the tag refreshes now (15 to 30 s for a BWR screen).")
                + $"  {result.Image.Payload.Length} bytes, {parts}, {watch.Elapsed.TotalSeconds:0.0} s.";
            AddLog("ok", StatusText);
            AddLog("info", $"Profile: {result.Image.ProfileOrigin}.");
            Link = result.Closed == false ? LinkState.Busy : LinkState.Ok;
            LinkText = result.Closed == false ? "BLE OPEN" : "BLE OK";
            if (result.Found is { } seen)
            {
                Post(() => OnFound(seen));
            }
        }
        catch (OperationCanceledException)
        {
            StatusText = "Send cancelled.";
            AddLog("warn", StatusText);
            Link = LinkState.Idle;
            LinkText = "BLE IDLE";
        }
        catch (Exception ex)
        {
            Fail("Send failed", ex);
        }
        finally
        {
            Busy = false;
            ProgressOn = false;
            _client.Log = null;
            _cts.Dispose();
            _cts = null;
        }
    }

    private void Fail(string what, Exception ex)
    {
        string message = ex is TagProtocolException or InvalidOperationException or ArgumentException
            ? ex.Message
            : $"{ex.GetType().Name}: {ex.Message}";
        StatusText = $"{what}: {message}";
        AddLog("error", StatusText);
        Link = LinkState.Fault;
        LinkText = "BLE FAULT";
    }

    // ---------------------------------------------------------------- test pattern

    /// <summary>The selected tag's test pattern (§6.9) as the tag will show it: TAGS tab.</summary>
    public TagBitmap? TestPattern
    {
        get => _testPattern;
        private set => SetProperty(ref _testPattern, value);
    }

    public string TestPatternText => Profile is { } p
        ? $"{p.Name}: drawing {p.Width}×{p.Height}, {p.VisibleHeight} rows seen, canvas {p.ScanWidth}×{p.ScanHeight}, " +
          $"turned {p.RotationCcw}°, mirror {(p.MirrorX ? "on" : "off")}, {p.PayloadBytes} bytes"
        : "Pick a tag whose type is known.";

    private void RefreshTestPattern()
    {
        OnPropertyChanged(nameof(TestPatternText));
        if (_tab != "tags" && !IsScreenshot)
        {
            return;
        }

        TestPattern = Profile is { } p ? DesignRenderer.RenderForProfile(QuickDesigns.TestPattern(p), p, null, _decoder, null) : null;
    }

    // ---------------------------------------------------------------- the tag list editor (TAGS tab)

    private string _editName = "", _editDescription = "", _editType = "auto", _editMirror = "auto", _editResolution = "", _editAddress = "";
    private string _editShift = "0";
    private bool _editInvert;

    public string EditName { get => _editName; set => SetProperty(ref _editName, value); }
    public string EditDescription { get => _editDescription; set => SetProperty(ref _editDescription, value); }
    public string EditType { get => _editType; set => SetProperty(ref _editType, value); }
    public string EditMirror { get => _editMirror; set => SetProperty(ref _editMirror, value); }
    public string EditResolution { get => _editResolution; set => SetProperty(ref _editResolution, value); }
    public string EditShift { get => _editShift; set => SetProperty(ref _editShift, value); }
    public bool EditInvert { get => _editInvert; set => SetProperty(ref _editInvert, value); }
    public string EditAddress { get => _editAddress; set => SetProperty(ref _editAddress, value); }

    /// <summary>The tag list's file, with %APPDATA% written as such (shorter, and no user name in screenshots).</summary>
    public string TagsFile
    {
        get
        {
            if (_client.Registry.Path is not { } p)
            {
                return "(built in, not saved)";
            }

            string appData = Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData);
            return p.StartsWith(appData, StringComparison.OrdinalIgnoreCase) ? "%APPDATA%" + p[appData.Length..] : p;
        }
    }

    /// <summary>The TYPE choices: auto (from the advertisement), the PickSmart type codes and the Poshiji models.</summary>
    public static IReadOnlyList<string> TypeChoices { get; } = ["auto", .. Choices.Types];

    private void LoadEditor(TagEntry? e, FoundTag? found)
    {
        EditName = e?.Name ?? found?.Name ?? "";
        EditDescription = e?.Description ?? "";
        EditType = e?.ParsedType?.ToString() ?? "auto";
        EditMirror = e?.Mirror switch { true => "on", false => "off", _ => "auto" };
        EditResolution = e?.Resolution ?? "";
        EditShift = (e?.Shift ?? 0).ToString(CultureInfo.InvariantCulture);
        EditInvert = e?.Invert ?? false;
        // The address is written only when the name does not give it (NEMR names; Poshiji names, the address reversed).
        bool nameGivesAddress = found is not null
            && (TagAddress.FromName(found.Name) == found.Address || XteAdvertisement.AddressFromName(found.Name) == found.Address);
        EditAddress = e?.Address ?? (found is not null && !nameGivesAddress ? TagAddress.Format(found.Address) : "");
    }

    private void UseFound()
    {
        if (_selectedFound is { } r)
        {
            var known = _client.Registry.Find(r.Tag.Name) ?? _client.Registry.FindByAddress(r.Tag.Address);
            LoadEditor(known, r.Tag);
            if (TagChoices.FirstOrDefault(c => c.Found?.Address == r.Tag.Address) is { } c)
            {
                SelectedTag = c;
            }
        }
    }

    private void SaveTag()
    {
        string name = EditName.Trim();
        var errors = new List<string>();
        if (name.Length == 0)
        {
            errors.Add("the name is empty (use the name the tag advertises: NEMR..., or 12 hex digits on a Poshiji tag)");
        }

        string? type = EditType.Trim() is "" or "auto" ? null : EditType.Trim();
        if (type is not null && TagType.Parse(type) is null)
        {
            errors.Add($"\"{type}\" is not a type (a PickSmart code in hexadecimal, 0033 or 410B, or a Poshiji model, PSJ-213)");
        }

        string? resolution = EditResolution.Trim().Length == 0 ? null : EditResolution.Trim();
        if (resolution is not null && ProfileCatalog.ParseSize(resolution) is null)
        {
            errors.Add($"\"{resolution}\" is not a canvas size (width x height, for example 128x296)");
        }

        if (!int.TryParse(EditShift.Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out int shift) || Math.Abs(shift) > 64)
        {
            errors.Add("the shift is a number of rows from −64 to 64");
        }

        string? address = EditAddress.Trim().Length == 0 ? null : EditAddress.Trim();
        if (address is not null && TagAddress.Parse(address) is null)
        {
            errors.Add($"\"{address}\" is not a Bluetooth address (FF:FF:92:94:39:40)");
        }

        if (errors.Count > 0)
        {
            Ask("The tag was not saved:\n• " + string.Join("\n• ", errors), "Tag list", MessageBoxButton.OK);
            return;
        }

        bool? mirror = EditMirror switch { "on" => true, "off" => false, _ => null };
        var entry = new TagEntry(name, EditDescription.Trim().Length == 0 ? null : EditDescription.Trim(), type, mirror, resolution, shift, EditInvert, address);
        _client.Registry.Set(entry);
        try
        {
            if (!IsScreenshot && _client.Registry.Path is not null)
            {
                _client.Registry.Save();
            }

            AddLog("info", $"Saved {name} in the tag list ({TagsFile}).");
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            AddLog("error", $"Could not save the tag list: {ex.Message}");
        }

        BuildTagChoices(name);
        foreach (var t in _found.Values.ToList())
        {
            OnFound(t);
        }
    }

    private void RemoveTag()
    {
        string name = EditName.Trim();
        if (_client.Registry.Find(name) is null)
        {
            return;
        }

        if (Ask($"Remove {name} from the tag list?", "Tag list", MessageBoxButton.YesNo) != MessageBoxResult.Yes)
        {
            return;
        }

        _client.Registry.Remove(name);
        try
        {
            if (_client.Registry.Path is not null)
            {
                _client.Registry.Save();
            }

            AddLog("info", $"Removed {name} from the tag list.");
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            AddLog("error", $"Could not save the tag list: {ex.Message}");
        }

        BuildTagChoices(null);
    }

    private void OpenTagsFolder()
    {
        if (_client.Registry.Path is { } p && Path.GetDirectoryName(p) is { } dir && Directory.Exists(dir) && !IsScreenshot)
        {
            Process.Start(new ProcessStartInfo("explorer.exe", $"/select,\"{p}\"") { UseShellExecute = true });
        }
    }

    // ---------------------------------------------------------------- log

    public void AddLog(string kind, string text)
    {
        if (_ui is not null && !_ui.CheckAccess())
        {
            Post(() => AddLog(kind, text));
            return;
        }

        LogLines.Add(new LogLine(DateTime.Now, kind, text));
        if (LogLines.Count > 5000)
        {
            LogLines.RemoveAt(0);
        }

        OnPropertyChanged(nameof(LogCount));
    }

    public string LogCount => $"{LogLines.Count} line{(LogLines.Count == 1 ? "" : "s")}";

    private void CopyLog()
    {
        var sb = new StringBuilder();
        foreach (var l in LogLines)
        {
            sb.Append(l.TimeText).Append("  ").Append(l.Kind.ToUpperInvariant().PadRight(6)).Append(' ').AppendLine(l.Text);
        }

        if (sb.Length > 0)
        {
            Clipboard.SetText(sb.ToString());
        }
    }

    /// <summary>Runs <paramref name="a"/> on the UI thread: at once when already there, else queued.</summary>
    private void Post(Action a)
    {
        if (_ui is null || _ui.CheckAccess())
        {
            a();
        }
        else
        {
            _ui.BeginInvoke(a);
        }
    }
}
