using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using Microsoft.Win32;

namespace DroverMini;

public partial class MainWindow : Window
{
    private const string RunKey = @"Software\Microsoft\Windows\CurrentVersion\Run";
    private const string RunValueName = "911Drover";

    private BitmapDecoder? _gifDecoder;
    private int _gifFrame;
    private DispatcherTimer? _gifTimer;

    public bool CloseToTray { get; set; }

    private static string DataDir => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "911Drover");

    private static string BinDir => Path.Combine(DataDir, "bin");

    private static string SourceBin => Path.Combine(AppContext.BaseDirectory, "bin");

    private static readonly string[] RequiredFiles = { "911drover.dll", "911drover-packet.bin" };

    public MainWindow()
    {
        InitializeComponent();
        LoadBannerGif();
        RefreshState();
    }

    protected override void OnClosing(CancelEventArgs e)
    {
        if (CloseToTray)
        {
            e.Cancel = true;
            Hide();
            return;
        }
        base.OnClosing(e);
    }

    private void LoadBannerGif()
    {
        try
        {
            var uri = new Uri("pack://application:,,,/Assets/banner.gif");
            using var stream = Application.GetResourceStream(uri)?.Stream;
            if (stream is null)
            {
                return;
            }
            _gifDecoder = BitmapDecoder.Create(stream, BitmapCreateOptions.None, BitmapCacheOption.OnLoad);
            if (_gifDecoder.Frames.Count > 0)
            {
                BannerImage.Source = _gifDecoder.Frames[0];
            }
            if (_gifDecoder.Frames.Count > 1)
            {
                _gifTimer = new DispatcherTimer(TimeSpan.FromMilliseconds(66), DispatcherPriority.Render,
                    (_, _) => NextGifFrame(), Dispatcher);
                _gifTimer.Start();
            }
        }
        catch
        {

        }
    }

    private void NextGifFrame()
    {
        if (_gifDecoder is null)
        {
            return;
        }
        _gifFrame = (_gifFrame + 1) % _gifDecoder.Frames.Count;
        BannerImage.Source = _gifDecoder.Frames[_gifFrame];
    }

    private void Window_MouseLeftButtonDown(object sender, MouseButtonEventArgs e)
    {
        if (e.OriginalSource is DependencyObject source && FindAncestor<Button>(source) is not null)
        {
            return;
        }
        try
        {
            DragMove();
        }
        catch
        {

        }
    }

    private static T? FindAncestor<T>(DependencyObject? current) where T : DependencyObject
    {
        while (current is not null)
        {
            if (current is T match)
            {
                return match;
            }
            current = VisualTreeHelper.GetParent(current);
        }
        return null;
    }

    private void Minimize_Click(object sender, RoutedEventArgs e)
    {
        WindowState = WindowState.Minimized;
    }

    private void Close_Click(object sender, RoutedEventArgs e)
    {
        Close();
    }

    private static bool IsInstalled()
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(RunKey);
            return key?.GetValue(RunValueName) is string;
        }
        catch
        {
            return false;
        }
    }

    private static bool AgentRunning()
    {
        try
        {
            using var mutex = Mutex.OpenExisting("Local\\911DroverWatcher");
            return true;
        }
        catch
        {
            return false;
        }
    }

    private static string DetectPhoenix()
    {
        try
        {
            var root = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Discord");
            if (!Directory.Exists(root))
            {
                return "غير مثبت";
            }

            var dirs = Directory.EnumerateDirectories(root, "phoenix-*", SearchOption.TopDirectoryOnly)
                .OrderByDescending(d => d, StringComparer.OrdinalIgnoreCase)
                .ToList();

            foreach (var dir in dirs)
            {
                var exe = Path.Combine(dir, "Discord.exe");
                if (File.Exists(exe))
                {
                    return dir;
                }
            }

            return "Not installed";
        }
        catch
        {
            return "Unknown";
        }
    }

    private void RefreshState()
    {
        var installed = IsInstalled();
        var running = AgentRunning();

        StatusIconOk.Visibility = installed && running ? Visibility.Visible : Visibility.Collapsed;
        StatusIconWarn.Visibility = installed && running ? Visibility.Collapsed : Visibility.Visible;

        if (installed && running)
        {
            StatusRing.Stroke = (Brush)FindResource("TealBrush");
            StatusCore.Fill = (Brush)FindResource("TealBrush");
            StatusTitle.Text = "Active";
            StatusSub.Text = "Agent is running. DLL is injected into Discord on every launch.";
            InstallButton.Content = BuildPrimaryContent("Active", "M4,12 L10,18 L20,6", "#2FE3AF");
            InstallButton.IsEnabled = false;
            UninstallButton.Visibility = Visibility.Visible;
            AgentStateText.Text = "Running";
            AgentStateText.Foreground = (Brush)FindResource("TealBrush");
            PhoenixPathText.Text = DetectPhoenix();
        }
        else if (installed)
        {
            StatusRing.Stroke = (Brush)FindResource("WarnBrush");
            StatusCore.Fill = (Brush)FindResource("WarnBrush");
            StatusTitle.Text = "Agent stopped";
            StatusSub.Text = "Click Reactivate to start the agent again.";
            InstallButton.Content = BuildPrimaryContent("Reactivate", "M20,8 A8,8 0 1 0 20,16", "#06231A");
            InstallButton.IsEnabled = true;
            UninstallButton.Visibility = Visibility.Visible;
            AgentStateText.Text = "Stopped";
            AgentStateText.Foreground = (Brush)FindResource("WarnBrush");
            PhoenixPathText.Text = DetectPhoenix();
        }
        else
        {
            StatusRing.Stroke = (Brush)FindResource("WarnBrush");
            StatusCore.Fill = (Brush)FindResource("WarnBrush");
            StatusTitle.Text = "Inactive";
            StatusSub.Text = "Click Activate to start the agent.";
            InstallButton.Content = BuildPrimaryContent("Activate", "M10,2 L20,12 L10,22 M2,12 H19", "#06231A");
            InstallButton.IsEnabled = true;
            UninstallButton.Visibility = Visibility.Collapsed;
            AgentStateText.Text = "Stopped";
            AgentStateText.Foreground = (Brush)FindResource("WarnBrush");
            PhoenixPathText.Text = DetectPhoenix();
        }
    }

    private static StackPanel BuildPrimaryContent(string text, string iconData, string stroke)
    {
        var brush = new SolidColorBrush((Color)ColorConverter.ConvertFromString(stroke));
        var panel = new StackPanel { Orientation = Orientation.Horizontal };
        panel.Children.Add(new System.Windows.Shapes.Path
        {
            Data = Geometry.Parse(iconData),
            Stroke = brush,
            StrokeThickness = 2.2,
            StrokeStartLineCap = PenLineCap.Round,
            StrokeEndLineCap = PenLineCap.Round,
            Width = 13,
            Height = 13,
            Stretch = Stretch.Uniform,
            VerticalAlignment = VerticalAlignment.Center,
        });
        panel.Children.Add(new System.Windows.Controls.TextBlock
        {
            Text = text,
            Margin = new Thickness(9, 0, 0, 0),
            VerticalAlignment = VerticalAlignment.Center,
            Foreground = brush,
            FontSize = 14.5,
            FontWeight = FontWeights.SemiBold,
        });
        return panel;
    }

    private void Install_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            Directory.CreateDirectory(BinDir);

            foreach (var fileName in RequiredFiles)
            {
                var source = Path.Combine(SourceBin, fileName);
                if (!File.Exists(source))
                {
                    ShowError($"ملف مفقود: {fileName}");
                    return;
                }
                var target = Path.Combine(BinDir, fileName);
                try { File.Copy(source, target, true); } catch { }
            }

            File.WriteAllText(Path.Combine(DataDir, "config.ini"),
                "mode=direct\ntrigger_size=74\nsleep_ms=50\npacket_file=911drover-packet.bin\n");

            using (var key = Registry.CurrentUser.CreateSubKey(RunKey))
            {
                key.SetValue(RunValueName, $"\"{Environment.ProcessPath}\" --agent");
            }

            StartAgent();
            System.Threading.Thread.Sleep(800);
            RefreshState();
        }
        catch (Exception ex)
        {
            ShowError(ex.Message);
        }
    }

    private void StartAgent()
    {
        if (AgentRunning())
        {
            return;
        }
        var exe = Environment.ProcessPath;
        if (string.IsNullOrEmpty(exe))
        {
            return;
        }
        Process.Start(new ProcessStartInfo
        {
            FileName = exe,
            Arguments = "--agent",
            WorkingDirectory = AppContext.BaseDirectory,
            UseShellExecute = false,
            CreateNoWindow = true,
            WindowStyle = ProcessWindowStyle.Hidden,
        });
    }

    private void Uninstall_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            using (var key = Registry.CurrentUser.CreateSubKey(RunKey))
            {
                key.DeleteValue(RunValueName, false);
            }

            try { Directory.Delete(DataDir, true); } catch { }

            RefreshState();
        }
        catch (Exception ex)
        {
            ShowError(ex.Message);
        }
    }

    private void ShowError(string message)
    {
        StatusTitle.Text = "Activation failed";
        StatusSub.Text = message;
    }
}
