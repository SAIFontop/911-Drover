using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using Microsoft.Win32;

namespace DroverMini;

internal static class PhoenixInjector
{
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenProcess(uint access, bool inherit, int processId);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr VirtualAllocEx(IntPtr process, IntPtr address, UIntPtr size, uint allocType, uint protect);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool WriteProcessMemory(IntPtr process, IntPtr address, byte[] buffer, UIntPtr size, out UIntPtr written);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr CreateRemoteThread(IntPtr process, IntPtr attributes, UIntPtr stackSize, IntPtr start, IntPtr parameter, uint flags, out uint threadId);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern uint WaitForSingleObject(IntPtr handle, uint milliseconds);

    [DllImport("kernel32.dll")]
    private static extern bool CloseHandle(IntPtr handle);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr GetModuleHandleW(string moduleName);

    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)]
    private static extern IntPtr GetProcAddress(IntPtr module, string functionName);

    public static bool Inject(int processId, string dllPath)
    {
        const uint ProcessCreateThread = 0x0002;
        const uint ProcessQueryInformation = 0x0400;
        const uint ProcessVmOperation = 0x0008;
        const uint ProcessVmWrite = 0x0020;
        const uint ProcessVmRead = 0x0010;

        IntPtr process = OpenProcess(ProcessCreateThread | ProcessQueryInformation |
            ProcessVmOperation | ProcessVmWrite | ProcessVmRead, false, processId);
        if (process == IntPtr.Zero)
        {
            return false;
        }
        try
        {
            byte[] data = Encoding.Unicode.GetBytes(dllPath + "\0");
            IntPtr remote = VirtualAllocEx(process, IntPtr.Zero, (UIntPtr)data.Length, 0x3000, 0x04);
            if (remote == IntPtr.Zero)
            {
                return false;
            }
            if (!WriteProcessMemory(process, remote, data, (UIntPtr)data.Length, out _))
            {
                return false;
            }
            IntPtr loadLibrary = GetProcAddress(GetModuleHandleW("kernel32.dll"), "LoadLibraryW");
            if (loadLibrary == IntPtr.Zero)
            {
                return false;
            }
            IntPtr thread = CreateRemoteThread(process, IntPtr.Zero, UIntPtr.Zero, loadLibrary, remote, 0, out _);
            if (thread == IntPtr.Zero)
            {
                return false;
            }
            WaitForSingleObject(thread, 10000);
            CloseHandle(thread);
            return true;
        }
        finally
        {
            CloseHandle(process);
        }
    }
}

internal sealed class PhoenixWatcher : IDisposable
{
    public const string RunKeyPath = @"Software\Microsoft\Windows\CurrentVersion\Run";
    public const string RunValueName = "911Drover";

    private readonly string _dllPath;
    private readonly Action _onStop;
    private readonly HashSet<int> _injected = new();
    private readonly object _gate = new();
    private System.Threading.Timer? _timer;

    public PhoenixWatcher(string dllPath, Action onStop)
    {
        _dllPath = dllPath;
        _onStop = onStop;
    }

    public void Start()
    {
        WriteLog("watcher started");
        _timer = new System.Threading.Timer(_ => Tick(), null, 0, 1500);
    }

    private static void WriteLog(string message)
    {
        try
        {
            var dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "911Drover");
            Directory.CreateDirectory(dir);
            File.AppendAllText(Path.Combine(dir, "watcher.log"), DateTime.Now.ToString("HH:mm:ss") + " " + message + Environment.NewLine);
        }
        catch
        {
        }
    }

    private void Tick()
    {
        try
        {
            if (!IsRegistered())
            {
                Stop();
                _onStop();
                return;
            }
            if (!File.Exists(_dllPath))
            {
                return;
            }
            foreach (var process in Process.GetProcessesByName("Discord"))
            {
                try
                {
                    string? path = null;
                    try { path = process.MainModule?.FileName; } catch { }
                    if (path is null || path.IndexOf("phoenix-", StringComparison.OrdinalIgnoreCase) < 0)
                    {
                        continue;
                    }
                    lock (_gate)
                    {
                        if (_injected.Contains(process.Id))
                        {
                            continue;
                        }
                    }
                    bool injected = PhoenixInjector.Inject(process.Id, _dllPath);
                    WriteLog("inject pid=" + process.Id + (injected ? " ok" : " failed"));
                    if (injected)
                    {
                        lock (_gate)
                        {
                            _injected.Add(process.Id);
                        }
                    }
                }
                catch
                {
                }
                finally
                {
                    process.Dispose();
                }
            }
        }
        catch
        {
        }
    }

    private static bool IsRegistered()
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(RunKeyPath);
            return key?.GetValue(RunValueName) is string;
        }
        catch
        {
            return false;
        }
    }

    public void Stop()
    {
        _timer?.Dispose();
        _timer = null;
    }

    public void Dispose()
    {
        Stop();
    }
}
