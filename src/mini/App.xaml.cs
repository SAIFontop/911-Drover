using System;
using System.IO;
using System.Threading;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using WinForms = System.Windows.Forms;

namespace DroverMini;

public partial class App : System.Windows.Application
{
    private Mutex? _watcherMutex;
    private WinForms.NotifyIcon? _tray;
    private PhoenixWatcher? _watcher;
    private MainWindow? _agentWindow;

    protected override void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);
        var args = Environment.GetCommandLineArgs();
        var shotIndex = Array.IndexOf(args, "--shot");
        if (shotIndex >= 0 && shotIndex + 1 < args.Length)
        {
            RunShot(args[shotIndex + 1]);
            return;
        }
        if (Array.IndexOf(args, "--agent") >= 0)
        {
            StartAgent();
            return;
        }
        var main = new MainWindow();
        main.Show();
    }

    private void StartAgent()
    {
        _watcherMutex = new Mutex(true, "Local\\911DroverWatcher", out var created);
        if (!created)
        {
            Shutdown();
            return;
        }
        ShutdownMode = ShutdownMode.OnExplicitShutdown;
        _agentWindow = new MainWindow { ShowInTaskbar = false, CloseToTray = true };
        _agentWindow.Show();
        _agentWindow.Hide();
        CreateTray();
        var dll = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "911Drover", "bin", "911drover.dll");
        _watcher = new PhoenixWatcher(dll, () => Dispatcher.BeginInvoke(new Action(ExitApp)));
        _watcher.Start();
    }

    private void CreateTray()
    {
        _tray = new WinForms.NotifyIcon { Text = "911 Drover" };
        try
        {
            _tray.Icon = System.Drawing.Icon.ExtractAssociatedIcon(Environment.ProcessPath!);
        }
        catch
        {
        }
        var menu = new WinForms.ContextMenuStrip();
        menu.Items.Add("Open", null, (_, _) => ShowMain());
        menu.Items.Add("Exit", null, (_, _) => ExitApp());
        _tray.ContextMenuStrip = menu;
        _tray.DoubleClick += (_, _) => ShowMain();
        _tray.Visible = true;
    }

    private void ShowMain()
    {
        if (_agentWindow is null)
        {
            return;
        }
        _agentWindow.Show();
        _agentWindow.Activate();
    }

    private void ExitApp()
    {
        _watcher?.Dispose();
        if (_tray is not null)
        {
            _tray.Visible = false;
            _tray.Dispose();
            _tray = null;
        }
        if (_watcherMutex is not null)
        {
            try { _watcherMutex.ReleaseMutex(); } catch { }
            _watcherMutex.Dispose();
            _watcherMutex = null;
        }
        Shutdown();
    }

    private void RunShot(string path)
    {
        var window = new MainWindow
        {
            ShowInTaskbar = false,
            WindowStartupLocation = WindowStartupLocation.Manual,
            Left = -4000,
            Top = -4000,
        };
        window.Show();
        var timer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(900) };
        timer.Tick += (_, _) =>
        {
            timer.Stop();
            try
            {
                SaveShot(window, path);
            }
            catch (Exception ex)
            {
                File.WriteAllText(path + ".error.txt", ex.ToString());
            }
            Shutdown();
        };
        timer.Start();
    }

    private static void SaveShot(Window window, string path)
    {
        if (window.Content is not FrameworkElement root)
        {
            File.WriteAllText(path + ".error.txt", "content is not FrameworkElement");
            return;
        }
        root.UpdateLayout();
        var width = (int)Math.Round(root.ActualWidth);
        var height = (int)Math.Round(root.ActualHeight);
        if (width <= 0 || height <= 0)
        {
            return;
        }
        var bitmap = new RenderTargetBitmap(width, height, 96, 96, PixelFormats.Pbgra32);
        bitmap.Render(root);
        var encoder = new PngBitmapEncoder();
        encoder.Frames.Add(BitmapFrame.Create(bitmap));
        using var stream = File.Create(path);
        encoder.Save(stream);
    }
}
