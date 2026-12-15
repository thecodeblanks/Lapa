using System.Runtime.InteropServices;

namespace Lapa;

// Mirrors lapa_native/api.h. Field order and types must match it exactly.
internal static class Native
{
    public const string Dll = "lapa_native.dll";

    public enum Mode { Light = 0, Normal = 1, Blizzard = 2 }

    [StructLayout(LayoutKind.Sequential)]
    public struct Stats
    {
        public int Flakes;
        public int People;
        public float Settled;
        public int Hidden;
    }

    [DllImport(Dll)] public static extern int lp_start(int mode, int snowing, int visitors);
    [DllImport(Dll)] public static extern void lp_stop();
    [DllImport(Dll)] public static extern void lp_set_mode(int mode);
    [DllImport(Dll)] public static extern void lp_set_snowing(int snowing);
    [DllImport(Dll)] public static extern void lp_set_visible(int visible);
    [DllImport(Dll)] public static extern void lp_clear();
    [DllImport(Dll)] public static extern void lp_set_visitors(int on);
    [DllImport(Dll)] public static extern int lp_get_stats(out Stats stats);
    [DllImport(Dll)] public static extern void lp_set_focus(int on);
    [DllImport(Dll)] public static extern void lp_set_sound(int on);
    [DllImport(Dll)] public static extern void lp_set_snowballs_burst_on_cursor(int on);
    [DllImport(Dll)] public static extern int lp_get_visible();
}
