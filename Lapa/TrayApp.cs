using System.Drawing.Drawing2D;
using System.Reflection;
using System.Runtime.InteropServices;

namespace Lapa;

// Lapa lives in the notification area; the snow itself runs in lapa_native.dll on its own thread.
internal sealed class TrayApp : ApplicationContext
{
    private readonly AppSettings settings;
    private readonly NotifyIcon tray;
    private readonly Icon icon;
    private readonly ToolStripMenuItem snowing, show, autostart, visitors, sound, focus, snowballsBurstOnCursor;
    private readonly ToolStripMenuItem[] modes;
    private readonly System.Windows.Forms.Timer visibilityTimer = new() { Interval = 200 };

    public TrayApp(AppSettings settings)
    {
        this.settings = settings;
        icon = MakeIcon();

        snowing = new ToolStripMenuItem(Strings.Snowing, null, (_, _) => SetSnowing(!this.settings.Snowing)) { Checked = settings.Snowing };
        modes = new[]
        {
            ModeItem(Strings.Light, Native.Mode.Light),
            ModeItem(Strings.Normal, Native.Mode.Normal),
            ModeItem(Strings.Blizzard, Native.Mode.Blizzard),
        };
        var intensity = new ToolStripMenuItem(Strings.Intensity);
        intensity.DropDownItems.AddRange(modes);
        visitors = new ToolStripMenuItem(Strings.Visitors, null, (_, _) => ToggleVisitors()) { Checked = settings.Visitors };
        show = new ToolStripMenuItem(Strings.ShowSnow, null, (_, _) => ToggleShow()) { Checked = true };
        sound = new ToolStripMenuItem(Strings.Sound, null, (_, _) => ToggleSound()) { Checked = settings.Sound };
        focus = new ToolStripMenuItem(Strings.Focus, null, (_, _) => ToggleFocus()) { Checked = settings.Focus };
        snowballsBurstOnCursor = new ToolStripMenuItem(Strings.SnowballsBurstOnCursor, null, (_, _) => ToggleSnowballsBurstOnCursor()) { Checked = settings.SnowballsBurstOnCursor };
        autostart = new ToolStripMenuItem(Strings.StartWithWindows, null, (_, _) => ToggleAutostart())
        {
            Checked = Autostart.IsOn(),
            Enabled = Autostart.Available,
        };

        var menu = new ContextMenuStrip();
        menu.Items.AddRange(new ToolStripItem[]
        {
            snowing,
            intensity,
            visitors,
            snowballsBurstOnCursor,
            sound,
            focus,
            show,
            new ToolStripMenuItem(Strings.ClearSnow, null, (_, _) => Native.lp_clear()),
            new ToolStripSeparator(),
            autostart,
            new ToolStripMenuItem(Strings.About, null, (_, _) => ShowAbout()),
            new ToolStripMenuItem(Strings.Quit, null, (_, _) => ExitThread()),
        });

        tray = new NotifyIcon { Icon = icon, Text = "Lapa", ContextMenuStrip = menu, Visible = true };
        tray.MouseClick += (_, e) => { if (e.Button == MouseButtons.Left) SetSnowing(!this.settings.Snowing); };

        if (Native.lp_start((int)settings.Mode, settings.Snowing ? 1 : 0, settings.Visitors ? 1 : 0) == 0)
        {
            MessageBox.Show(Strings.StartFailed, "Lapa", MessageBoxButtons.OK, MessageBoxIcon.Error);
            tray.Visible = false;
            // ExitThread before Application.Run has started would be lost, so leave from the first idle moment.
            Application.Idle += ExitOnIdle;
        }
        else
        {
            Native.lp_set_sound(settings.Sound ? 1 : 0);
            Native.lp_set_focus(settings.Focus ? 1 : 0);
            Native.lp_set_snowballs_burst_on_cursor(settings.SnowballsBurstOnCursor ? 1 : 0);
            visibilityTimer.Tick += (_, _) => show.Checked = Native.lp_get_visible() != 0;
            visibilityTimer.Start();
        }
    }

    private void ExitOnIdle(object? sender, EventArgs e)
    {
        Application.Idle -= ExitOnIdle;
        ExitThread();
    }

    private ToolStripMenuItem ModeItem(string text, Native.Mode mode) =>
        new(text, null, (_, _) => SetMode(mode)) { Checked = settings.Mode == mode };

    private void SetMode(Native.Mode mode)
    {
        settings.Mode = mode;
        for (int i = 0; i < modes.Length; i++) modes[i].Checked = i == (int)mode;
        Native.lp_set_mode((int)mode);
        if (!settings.Snowing) SetSnowing(true);
        settings.Save();
    }

    private void SetSnowing(bool on)
    {
        settings.Snowing = on;
        snowing.Checked = on;
        Native.lp_set_snowing(on ? 1 : 0);
        settings.Save();
    }

    private void ToggleVisitors()
    {
        settings.Visitors = !settings.Visitors;
        visitors.Checked = settings.Visitors;
        Native.lp_set_visitors(settings.Visitors ? 1 : 0);
        settings.Save();
    }

    private void ToggleShow()
    {
        show.Checked = !show.Checked;
        Native.lp_set_visible(show.Checked ? 1 : 0);
    }

    private void ToggleSound()
    {
        settings.Sound = !settings.Sound;
        sound.Checked = settings.Sound;
        Native.lp_set_sound(settings.Sound ? 1 : 0);
        settings.Save();
    }

    private void ToggleFocus()
    {
        settings.Focus = !settings.Focus;
        focus.Checked = settings.Focus;
        Native.lp_set_focus(settings.Focus ? 1 : 0);
        settings.Save();
    }

    private void ToggleSnowballsBurstOnCursor()
    {
        settings.SnowballsBurstOnCursor = !settings.SnowballsBurstOnCursor;
        snowballsBurstOnCursor.Checked = settings.SnowballsBurstOnCursor;
        Native.lp_set_snowballs_burst_on_cursor(settings.SnowballsBurstOnCursor ? 1 : 0);
        settings.Save();
    }

    private void ToggleAutostart()
    {
        bool want = !autostart.Checked;
        // The registry write can wait while security software asks the user, so keep it off the UI thread.
        Task.Run(() => Autostart.TrySet(want)).ContinueWith(t =>
        {
            if (t.Result is { } error)
                MessageBox.Show($"{Strings.AutostartFailed}\n{error}", "Lapa", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            autostart.Checked = Autostart.IsOn();
        }, TaskScheduler.FromCurrentSynchronizationContext());
    }

    private static void ShowAbout()
    {
        string version = Assembly.GetExecutingAssembly().GetCustomAttribute<AssemblyInformationalVersionAttribute>()?.InformationalVersion ?? "";
        MessageBox.Show(Strings.AboutText(version), Strings.About, MessageBoxButtons.OK, MessageBoxIcon.Information);
    }

    protected override void ExitThreadCore()
    {
        visibilityTimer.Stop();
        visibilityTimer.Dispose();
        Native.lp_stop();
        tray.Visible = false;
        tray.Dispose();
        base.ExitThreadCore();
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing) icon.Dispose();
        base.Dispose(disposing);
    }

    [DllImport("user32.dll")] private static extern bool DestroyIcon(IntPtr handle);

    // A six-armed snowflake, drawn with a dark outline so it reads on both light and dark taskbars.
    private static Icon MakeIcon()
    {
        const int S = 32;
        using var bmp = new Bitmap(S, S);
        using (var g = Graphics.FromImage(bmp))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            using var outline = new Pen(Color.FromArgb(220, 30, 55, 95), 5f) { StartCap = LineCap.Round, EndCap = LineCap.Round };
            using var fill = new Pen(Color.FromArgb(255, 225, 240, 255), 2.4f) { StartCap = LineCap.Round, EndCap = LineCap.Round };
            foreach (var pen in new[] { outline, fill })
            {
                for (int i = 0; i < 6; i++)
                {
                    double a = i * Math.PI / 3 - Math.PI / 2;
                    PointF At(double r, double da = 0) => new((float)(S / 2 + r * Math.Cos(a + da)), (float)(S / 2 + r * Math.Sin(a + da)));
                    g.DrawLine(pen, At(0), At(13));
                    PointF mid = At(8);
                    g.DrawLine(pen, mid, new PointF(mid.X + (float)(4.5 * Math.Cos(a + 0.9)), mid.Y + (float)(4.5 * Math.Sin(a + 0.9))));
                    g.DrawLine(pen, mid, new PointF(mid.X + (float)(4.5 * Math.Cos(a - 0.9)), mid.Y + (float)(4.5 * Math.Sin(a - 0.9))));
                }
            }
        }
        IntPtr h = bmp.GetHicon();
        try { return (Icon)Icon.FromHandle(h).Clone(); }
        finally { DestroyIcon(h); }
    }
}
