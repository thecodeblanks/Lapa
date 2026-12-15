using System.Globalization;

namespace Lapa;

// Turkish when Windows is in Turkish, English otherwise.
internal static class Strings
{
    private static readonly bool Tr = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "tr";

    public static string Snowing => Tr ? "Kar yağsın" : "Let it snow";
    public static string Intensity => Tr ? "Yoğunluk" : "Intensity";
    public static string Light => Tr ? "Hafif" : "Light";
    public static string Normal => Tr ? "Normal" : "Steady";
    public static string Blizzard => Tr ? "Tipi" : "Blizzard";
    public static string Visitors => Tr ? "Ziyaretçiler gelsin" : "Visitors";
    public static string Sound => Tr ? "Ses" : "Sound";
    public static string Focus => Tr ? "Odak modu" : "Focus mode";
    public static string SnowballsBurstOnCursor => Tr ? "Kartopları imlece değince patlasın" : "Snowballs burst on the cursor";
    public static string ShowSnow => Tr ? "Karı göster (Ctrl+Alt+S)" : "Show snow (Ctrl+Alt+S)";
    public static string ClearSnow => Tr ? "Karı temizle" : "Clear the snow";
    public static string StartWithWindows => Tr ? "Windows ile başlat" : "Start with Windows";
    public static string About => Tr ? "Lapa hakkında" : "About Lapa";
    public static string Quit => Tr ? "Çıkış" : "Quit";
    public static string StartFailed => Tr
        ? "Lapa kar katmanını açamadı. Ekran kartı sürücünüz Direct3D 11'i desteklemiyor olabilir."
        : "Lapa could not open its snow layer. Your graphics driver may not support Direct3D 11.";
    public static string AutostartFailed => Tr ? "Windows ile başlatma ayarı değiştirilemedi:" : "Could not change the start-with-Windows setting:";

    public static string AboutText(string version) => Tr
        ? $"Lapa {version}\nMasaüstünüze kar yağdırır: kar pencerelerin ve görev çubuğunun üstünde birikir, " +
          "pencereyi sallayınca dökülür, fareyle hızlıca geçince savrulur.\n\n" +
          "© 2026 CodeBlanks"
        : $"Lapa {version}\nSnow for your desktop: it settles on window tops and the taskbar, falls off when you " +
          "shake a window, and scatters when the cursor sweeps through it.\n\n" +
          "© 2026 CodeBlanks";
}
