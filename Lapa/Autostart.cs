using Microsoft.Win32;
using System.Security;

namespace Lapa;

// Starting at sign-in through the per-user Run key, the entry Task Manager lists under Startup apps.
// Taken from Rug: written only when the user changes the setting, and a write already in place is skipped.
internal static class Autostart
{
    private const string RunKey = @"Software\Microsoft\Windows\CurrentVersion\Run";
    private const string ApprovedKey = @"Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run";
    private const string ValueName = "Lapa";

    // Started as "dotnet Lapa.dll" the process is the .NET host, which must not be what Windows starts at sign-in.
    public static bool Available =>
        Environment.ProcessPath is { } exe && !Path.GetFileName(exe).Equals("dotnet.exe", StringComparison.OrdinalIgnoreCase);

    public static bool IsOn()
    {
        if (!Available) return false;
        using RegistryKey? run = Registry.CurrentUser.OpenSubKey(RunKey);
        if (run?.GetValue(ValueName) as string != Command) return false;
        return !TurnedOffInTaskManager();
    }

    // Returns null on success, or why Windows refused the change.
    public static string? TrySet(bool on)
    {
        try
        {
            using RegistryKey run = Registry.CurrentUser.CreateSubKey(RunKey);
            if (!on)
            {
                run.DeleteValue(ValueName, throwOnMissingValue: false);
                return null;
            }
            if (run.GetValue(ValueName) as string != Command)
                run.SetValue(ValueName, Command);
            if (TurnedOffInTaskManager())
            {
                using RegistryKey? approved = Registry.CurrentUser.OpenSubKey(ApprovedKey, writable: true);
                approved?.DeleteValue(ValueName, throwOnMissingValue: false);
            }
            return null;
        }
        catch (Exception e) when (e is UnauthorizedAccessException or SecurityException or IOException)
        {
            return e.Message;
        }
    }

    private static string Command => $"\"{Environment.ProcessPath}\"";

    // Entries Task Manager turned off start with an odd first byte in StartupApproved (measured by Rug on Windows 11).
    private static bool TurnedOffInTaskManager()
    {
        using RegistryKey? approved = Registry.CurrentUser.OpenSubKey(ApprovedKey);
        return approved?.GetValue(ValueName) is byte[] { Length: > 0 } flags && (flags[0] & 1) != 0;
    }
}
