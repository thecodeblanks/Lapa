using System.Runtime.InteropServices;

// Windows APIs come only from System32, so a DLL dropped next to Lapa.exe (often the Downloads folder) is never loaded.
[assembly: DefaultDllImportSearchPaths(DllImportSearchPath.System32)]

namespace Lapa;

internal static class Program
{
    const string SingleInstanceName = @"Local\Lapa.SingleInstance";

    [STAThread]
    static void Main()
    {
        // lapa_native.dll is loaded by its full path in the app folder and nowhere else.
        NativeLibrary.SetDllImportResolver(typeof(Program).Assembly, (name, _, _) =>
            name == Native.Dll ? NativeLibrary.Load(Path.Combine(AppContext.BaseDirectory, name)) : IntPtr.Zero);

        using var mutex = new Mutex(true, SingleInstanceName, out bool first);
        if (!first) return;

        Application.SetHighDpiMode(HighDpiMode.PerMonitorV2);
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new TrayApp(AppSettings.Load()));
    }
}
