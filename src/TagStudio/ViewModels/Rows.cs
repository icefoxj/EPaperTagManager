using System.Collections.ObjectModel;
using CommunityToolkit.Mvvm.ComponentModel;
using EPaperTags.Core.Codec;
using EPaperTags.Core.Designs;
using EPaperTags.Core.Registry;
using EPaperTags.Windows.Bluetooth;

namespace TagStudio.ViewModels;

public enum RowKind
{
    Int,
    Number,
    Text,
    MultiText,
    Choice,
    Bool,
    Info,
}

/// <summary>
/// One row of the PROPERTIES panel: a label and an editor. The view model builds the rows for the selected element
/// (or the design) and applies each change through <see cref="Apply"/>.
/// </summary>
public sealed class PropertyRow : ObservableObject
{
    private string _text = "";
    private bool _flag;
    private string? _choice;
    private bool _invalid;

    public required string Key { get; init; }
    public required string Label { get; init; }
    public required RowKind Kind { get; init; }
    public string ToolTip { get; init; } = "";
    public IReadOnlyList<string> Options { get; init; } = [];

    /// <summary>Called with the row when the user changes it; returns false when the value is not valid.</summary>
    public Func<PropertyRow, bool>? Apply { get; init; }

    /// <summary>Writes the element's current value into the row (null: the view model handles the key itself).</summary>
    public Action<PropertyRow, Element>? Read { get; init; }

    /// <summary>Set while the view model writes values into the row (no apply).</summary>
    internal bool Loading { get; set; }

    public bool IsInt => Kind == RowKind.Int;
    public bool IsNumber => Kind == RowKind.Number;
    public bool IsText => Kind is RowKind.Text or RowKind.Int or RowKind.Number;
    public bool IsMultiText => Kind == RowKind.MultiText;
    public bool IsChoice => Kind == RowKind.Choice;
    public bool IsBool => Kind == RowKind.Bool;
    public bool IsInfo => Kind == RowKind.Info;

    public string Text
    {
        get => _text;
        set
        {
            if (SetProperty(ref _text, value) && !Loading)
            {
                Invalid = Apply?.Invoke(this) == false;
            }
        }
    }

    public bool Flag
    {
        get => _flag;
        set
        {
            if (SetProperty(ref _flag, value) && !Loading)
            {
                Apply?.Invoke(this);
            }
        }
    }

    public string? Choice
    {
        get => _choice;
        set
        {
            if (SetProperty(ref _choice, value) && !Loading && value is not null)
            {
                Apply?.Invoke(this);
            }
        }
    }

    /// <summary>The text does not parse: shown in red-orange, nothing applied.</summary>
    public bool Invalid
    {
        get => _invalid;
        private set => SetProperty(ref _invalid, value);
    }

    /// <summary>Writes a value into the row without applying it.</summary>
    public void Load(string? text = null, bool? flag = null, string? choice = null)
    {
        Loading = true;
        try
        {
            if (text is not null && text != _text)
            {
                Text = text;
            }

            if (flag is bool f)
            {
                Flag = f;
            }

            if (choice is not null)
            {
                Choice = choice;
            }

            Invalid = false;
        }
        finally
        {
            Loading = false;
        }
    }
}

/// <summary>One element in the ELEMENTS list (top of the list = drawn last, on top).</summary>
public sealed class ElementRow(Element element, int index, bool hidden) : ObservableObject
{
    public Element Element { get; } = element;
    public int Index { get; } = index;
    public string Number => (Index + 1).ToString("00", System.Globalization.CultureInfo.InvariantCulture);
    public string Label => Element.Describe();
    public bool Hidden { get; } = hidden;
    public bool Locked => Element.Locked;
    public string Flags => (Element.Locked ? "LOCK " : "") + (Hidden ? "HIDE" : "") + (Element.ShowIf.Length > 0 ? $" IF {{{Element.ShowIf}}}" : "");
}

/// <summary>One placeholder of the design in the VALUES panel: its sample value, saved in the file.</summary>
public sealed class ValueRow(string key, string value, Action<string, string> apply) : ObservableObject
{
    private string _value = value;

    public string Key { get; } = key;
    public string Braced => "{" + Key + "}";

    public string Value
    {
        get => _value;
        set
        {
            if (SetProperty(ref _value, value))
            {
                apply(Key, value);
            }
        }
    }
}

/// <summary>A tag the user can pick: from the tag list, from a scan, or both.</summary>
public sealed class TagChoice(string name, TagEntry? entry, FoundTag? found, TagProfile? profile, string profileText)
{
    public string Name { get; } = name;
    public TagEntry? Entry { get; } = entry;
    public FoundTag? Found { get; } = found;
    public TagProfile? Profile { get; } = profile;
    public string ProfileText { get; } = profileText;

    public string Display
    {
        get
        {
            string what = Entry?.Description ?? Profile?.Name ?? "type unknown";
            string signal = Found is null ? "" : $"  {Found.Rssi} dBm";
            return $"{Name}  ·  {what}{signal}";
        }
    }

    public override string ToString() => Display;
}

/// <summary>A tag seen by the last scan (TAGS tab).</summary>
public sealed class FoundRow(FoundTag tag, string profile, bool known)
{
    public FoundTag Tag { get; } = tag;
    public string Name => Tag.Name ?? "(no name)";
    public string Address => EPaperTags.Core.Advertising.TagAddress.Format(Tag.Address);
    public string Rssi => $"{Tag.Rssi} dBm";
    public string Battery => Tag.BatteryText;
    public string Type => Tag.TypeText;
    public string Profile { get; } = profile;
    public bool Known { get; } = known;
    public string KnownText => Known ? "IN LIST" : "NEW";
}

/// <summary>A log line with its time and kind (info, packet, warning, error).</summary>
public sealed record LogLine(DateTime Time, string Kind, string Text)
{
    public string TimeText => Time.ToString("HH:mm:ss.fff", System.Globalization.CultureInfo.InvariantCulture);

    /// <summary>The line as listed: long packets cut (COPY copies them whole).</summary>
    public string Display => Text.Length <= 150 ? Text : $"{Text[..138]} … ({Text.Length} chars)";
}

public sealed class Choices
{
    public static readonly string[] Paints = ["black", "white", "red", "yellow", "none"];
    public static readonly string[] Inks = ["black", "white", "red", "yellow"];
    public static readonly string[] Fonts = ["sans", "tech", "mech"];
    public static readonly string[] Aligns = ["left", "center", "right"];
    public static readonly string[] VAligns = ["top", "middle", "bottom"];
    public static readonly string[] Fits = ["contain", "cover", "stretch"];
    public static readonly string[] Mirrors = ["auto", "on", "off"];
    /// <summary>The PickSmart type codes, then the Poshiji models.</summary>
    public static readonly ObservableCollection<string> Types = new(
        ProfileCatalog.PickerTypes.Select(t => t.ToString("X4")).Concat(XteCatalog.Models.Select(m => m.Name)));
}
