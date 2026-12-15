using System.Text.Json;

namespace Lapa;

// Kept in %APPDATA%\Lapa\settings.json.
internal sealed class AppSettings
{
    public Native.Mode Mode { get; set; } = Native.Mode.Normal;
    public bool Snowing { get; set; } = true;
    public bool Visitors { get; set; } = true;
    public bool Sound { get; set; } = false;
    public bool Focus { get; set; } = false;
    public bool SnowballsBurstOnCursor { get; set; } = true;

    private static string FilePath =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "Lapa", "settings.json");

    public static AppSettings Load()
    {
        try
        {
            if (File.Exists(FilePath) && JsonSerializer.Deserialize<AppSettings>(File.ReadAllText(FilePath)) is { } s)
            {
                if (!Enum.IsDefined(s.Mode)) s.Mode = Native.Mode.Normal;
                return s;
            }
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException) { }
        return new AppSettings();
    }

    public void Save()
    {
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(FilePath)!);
            File.WriteAllText(FilePath, JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true }));
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
    }
}
