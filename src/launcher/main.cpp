#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <conio.h>
#include <cstdio>
#include <string>
#include <vector>
#include <filesystem>

#pragma comment(lib, "shell32.lib")

namespace fs = std::filesystem;

static bool g_noPause = false;

static void PauseIfStandalone() {
    if (g_noPause) {
        return;
    }
    DWORD plist[4];
    DWORD n = GetConsoleProcessList(plist, 4);
    if (n == 1) {
        printf("\nDone. Press Enter to close...\n");
        fflush(stdout);
        _getch();
    }
}

static std::wstring GetLocalAppData() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    return (n && n < MAX_PATH) ? std::wstring(buf) : L"";
}

static std::wstring FindPhoenixExe() {
    std::wstring discord = GetLocalAppData() + L"\\Discord";
    std::vector<std::wstring> candidates;
    std::error_code ec;
    if (fs::exists(discord, ec)) {
        for (auto& e : fs::directory_iterator(discord, ec)) {
            if (!e.is_directory()) {
                continue;
            }
            std::wstring name = e.path().filename().wstring();
            if (name.rfind(L"phoenix-", 0) == 0) {
                std::wstring exe = e.path().wstring() + L"\\Discord.exe";
                if (fs::exists(exe)) {
                    candidates.push_back(exe);
                }
            }
        }
    }
    if (candidates.empty()) {
        return L"";
    }
    std::wstring best;
    auto bestTime = fs::file_time_type::min();
    for (auto& c : candidates) {
        auto t = fs::last_write_time(c, ec);
        if (t > bestTime) {
            bestTime = t;
            best = c;
        }
    }
    return best;
}

static std::wstring FindStubExe() {
    return GetLocalAppData() + L"\\Discord\\Discord.exe";
}

static bool IsPhoenixRunning(DWORD* pidOut) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        printf("[dbg] CreateToolhelp32Snapshot failed: %lu\n", GetLastError());
        return false;
    }
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    bool found = false;
    int total = 0;
    int discordNamed = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            total++;
            if (_wcsicmp(pe.szExeFile, L"Discord.exe") != 0) {

                if (wcsstr(pe.szExeFile, L"iscord") != nullptr || wcsstr(pe.szExeFile, L"Iscord") != nullptr) {
                    printf("[dbg] name-mismatch pid=%lu szExeFile=%ls\n", pe.th32ProcessID, pe.szExeFile);
                }
                continue;
            }
            discordNamed++;
            HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (h) {
                wchar_t path[MAX_PATH] = {0};
                DWORD size = MAX_PATH;
                if (QueryFullProcessImageNameW(h, 0, path, &size)) {
                    printf("[dbg] candidate pid=%lu path=%ls\n", pe.th32ProcessID, path);
                    if (wcsstr(path, L"phoenix-") != nullptr) {
                        *pidOut = pe.th32ProcessID;
                        found = true;
                        CloseHandle(h);
                        break;
                    }
                } else {
                    printf("[dbg] pid=%lu QueryFullProcessImageName failed: %lu\n", pe.th32ProcessID, GetLastError());
                }
                CloseHandle(h);
            } else {
                printf("[dbg] pid=%lu OpenProcess failed: %lu\n", pe.th32ProcessID, GetLastError());
            }
        } while (Process32NextW(snap, &pe));
    } else {
        printf("[dbg] Process32FirstW failed: %lu\n", GetLastError());
    }
    printf("[dbg] enumerated=%d discordNamed=%d\n", total, discordNamed);
    CloseHandle(snap);
    return found;
}

static bool InModuleList(DWORD pid) {
    bool found = false;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (snap != INVALID_HANDLE_VALUE) {
        MODULEENTRY32W me{};
        me.dwSize = sizeof(me);
        if (Module32FirstW(snap, &me)) {
            do {
                if (wcsstr(me.szModule, L"911drover") != nullptr) {
                    found = true;
                    break;
                }
            } while (Module32NextW(snap, &me));
        }
        CloseHandle(snap);
    }
    return found;
}

static bool ReadFileContains(const std::string& path, const std::string& mark) {
    FILE* f = nullptr;
    fopen_s(&f, path.c_str(), "r");
    if (!f) {
        return false;
    }
    char buf[4096];
    std::string all;
    while (fgets(buf, sizeof(buf), f)) {
        all += buf;
    }
    fclose(f);
    return all.find(mark) != std::string::npos;
}

static bool VerifyDllLoaded(DWORD pid) {
    std::string mark = "pid=" + std::to_string(pid);
    std::vector<std::string> candidates;

    char base[MAX_PATH] = {0};
    DWORD envn = GetEnvironmentVariableA("LOCALAPPDATA", base, MAX_PATH);
    if (envn > 0 && envn < MAX_PATH) {
        candidates.push_back(std::string(base) + "\\911Drover\\logs\\911drover.log");
    }
    char tmp[MAX_PATH] = {0};
    DWORD tn = GetEnvironmentVariableA("TEMP", tmp, MAX_PATH);
    if (tn > 0 && tn < MAX_PATH) {
        candidates.push_back(std::string(tmp) + "\\911drover.log");
    }
    {
        wchar_t selfPath[MAX_PATH];
        GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
        std::wstring wdir = fs::path(selfPath).parent_path().wstring();
        char dir[MAX_PATH] = {0};
        WideCharToMultiByte(CP_ACP, 0, wdir.c_str(), -1, dir, MAX_PATH, nullptr, nullptr);
        candidates.push_back(std::string(dir) + "\\911drover.log");
    }

    for (int i = 0; i < 30; i++) {
        Sleep(300);
        for (auto& c : candidates) {
            if (ReadFileContains(c, mark)) {
                return true;
            }
        }
    }
    return false;
}

static bool InjectRunning(DWORD pid, const std::wstring& dllPath) {
    HANDLE hProc = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!hProc) {
        printf("[dbg] OpenProcess(%lu) failed: %lu\n", pid, GetLastError());
        return false;
    }
    size_t bytes = (dllPath.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(hProc, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) {
        printf("[dbg] VirtualAllocEx failed: %lu\n", GetLastError());
        CloseHandle(hProc);
        return false;
    }
    if (!WriteProcessMemory(hProc, remote, dllPath.c_str(), bytes, nullptr)) {
        printf("[dbg] WriteProcessMemory failed: %lu\n", GetLastError());
        CloseHandle(hProc);
        return false;
    }
    auto loadLib = (LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
    HANDLE hThread = CreateRemoteThread(hProc, nullptr, 0, loadLib, remote, 0, nullptr);
    if (!hThread) {
        printf("[dbg] CreateRemoteThread failed: %lu\n", GetLastError());
        CloseHandle(hProc);
        return false;
    }
    WaitForSingleObject(hThread, 10000);
    CloseHandle(hThread);
    CloseHandle(hProc);
    return true;
}

static int LaunchViaShellAndInject(const std::wstring& dllPath, bool noInject) {
    DWORD running = 0;
    if (IsPhoenixRunning(&running)) {
        printf("[!] Phoenix already running (pid=%lu). Close it first.\n", running);
        return 1;
    }
    std::wstring stub = FindStubExe();
    if (!fs::exists(stub)) {
        printf("[!] Discord launcher not found: %ls\n", stub.c_str());
        return 1;
    }
    std::wstring stubDir = fs::path(stub).parent_path().wstring();

    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"open";
    sei.lpFile = stub.c_str();
    sei.lpDirectory = stubDir.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
        printf("[!] ShellExecuteEx failed: %lu\n", GetLastError());
        return 1;
    }
    printf("[*] Started official Discord launcher via shell (process=%p)\n", (void*)sei.hProcess);

    DWORD phoenixPid = 0;
    for (int i = 0; i < 120; i++) {
        Sleep(500);
        if (IsPhoenixRunning(&phoenixPid)) {
            break;
        }
    }
    if (sei.hProcess) {
        CloseHandle(sei.hProcess);
    }
    if (!phoenixPid) {
        printf("[!] Phoenix process did not appear\n");
        return 1;
    }
    if (noInject) {
        printf("[*] Phoenix detected: pid=%lu. No injection requested.\n", phoenixPid);
        PauseIfStandalone();
        return 0;
    }
    printf("[*] Phoenix detected: pid=%lu. Injecting...\n", phoenixPid);

    bool injected = false;
    for (int attempt = 1; attempt <= 40 && !injected; attempt++) {
        Sleep(300);
        if (InjectRunning(phoenixPid, dllPath)) {
            Sleep(400);
            if (InModuleList(phoenixPid)) {
                injected = true;
                printf("[+] 911drover.dll is in the Phoenix module list (pid=%lu)\n", phoenixPid);
            }
        }
    }
    if (injected) {
        bool logged = VerifyDllLoaded(phoenixPid);
        printf(logged ? "[+] DLL log confirmed\n" : "[*] DLL log not observed (dev fallback may apply)\n");
    } else {
        printf("[!] Injection failed after retries\n");
    }
    PauseIfStandalone();
    return injected ? 0 : 2;
}

static int WatchAndInject(const std::wstring& dllPath, bool noInject) {
    printf("[*] Waiting for Discord Phoenix to start (open Discord normally)...\n");
    fflush(stdout);
    DWORD pid = 0;
    bool seen = false;
    for (int i = 0; i < 1200; i++) {
        if (IsPhoenixRunning(&pid)) {
            seen = true;
            break;
        }
        Sleep(500);
    }
    if (!seen) {
        printf("[!] Phoenix did not appear (timed out)\n");
        return 1;
    }
    printf("[*] Phoenix detected: pid=%lu\n", pid);
    fflush(stdout);
    Sleep(1500);
    if (noInject) {
        printf("[*] No injection requested.\n");
        PauseIfStandalone();
        return 0;
    }

    bool injected = false;
    for (int attempt = 1; attempt <= 40 && !injected; attempt++) {
        Sleep(300);
        if (InjectRunning(pid, dllPath)) {
            Sleep(400);
            if (InModuleList(pid)) {
                injected = true;
                printf("[+] 911drover.dll is in the Phoenix module list (pid=%lu)\n", pid);
            }
        }
    }
    if (injected) {
        bool logged = VerifyDllLoaded(pid);
        printf(logged ? "[+] DLL log confirmed. You can join a voice channel now.\n"
                      : "[*] DLL log not observed (dev fallback may apply)\n");
    } else {
        printf("[!] Injection failed after retries\n");
    }
    PauseIfStandalone();
    return injected ? 0 : 2;
}

static int LaunchViaCmdAndInject(const std::wstring& dllPath, bool noInject) {
    DWORD running = 0;
    if (IsPhoenixRunning(&running)) {
        printf("[!] Phoenix already running (pid=%lu). Close it first.\n", running);
        return 1;
    }
    std::wstring stub = FindStubExe();
    if (!fs::exists(stub)) {
        printf("[!] Discord launcher not found: %ls\n", stub.c_str());
        return 1;
    }
    wchar_t sysDir[MAX_PATH] = {0};
    GetSystemDirectoryW(sysDir, MAX_PATH);
    std::wstring cmdExe = std::wstring(sysDir) + L"\\cmd.exe";
    std::wstring cmdline = L"/c start \"\" \"" + stub + L"\"";
    std::vector<wchar_t> cmdBuf(cmdline.begin(), cmdline.end());
    cmdBuf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring workDir = fs::path(stub).parent_path().wstring();
    printf("[*] Launching official Discord launcher via cmd (signed parent)...\n");
    if (!CreateProcessW(cmdExe.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE,
        CREATE_NO_WINDOW, nullptr, workDir.c_str(), &si, &pi)) {
        printf("[!] CreateProcessW(cmd) failed: %lu\n", GetLastError());
        return 1;
    }
    WaitForSingleObject(pi.hProcess, 15000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    DWORD phoenixPid = 0;
    for (int i = 0; i < 120; i++) {
        Sleep(500);
        if (IsPhoenixRunning(&phoenixPid)) {
            break;
        }
    }
    if (!phoenixPid) {
        printf("[!] Phoenix process did not appear\n");
        return 1;
    }
    printf("[*] Phoenix detected: pid=%lu\n", phoenixPid);
    if (noInject) {
        printf("[*] No injection requested.\n");
        PauseIfStandalone();
        return 0;
    }

    bool injected = false;
    for (int attempt = 1; attempt <= 40 && !injected; attempt++) {
        Sleep(300);
        if (InjectRunning(phoenixPid, dllPath)) {
            Sleep(400);
            if (InModuleList(phoenixPid)) {
                injected = true;
                printf("[+] 911drover.dll is in the Phoenix module list (pid=%lu)\n", phoenixPid);
            }
        }
    }
    if (injected) {
        bool logged = VerifyDllLoaded(phoenixPid);
        printf(logged ? "[+] DLL log confirmed\n" : "[*] DLL log not observed (dev fallback may apply)\n");
    } else {
        printf("[!] Injection failed after retries\n");
    }
    PauseIfStandalone();
    return injected ? 0 : 2;
}

static int LaunchViaStubAndInject(const std::wstring& dllPath, bool noInject) {
    DWORD running = 0;
    if (IsPhoenixRunning(&running)) {
        printf("[!] Phoenix already running (pid=%lu). Close it first.\n", running);
        return 1;
    }
    std::wstring stub = FindStubExe();
    if (!fs::exists(stub)) {
        printf("[!] Discord launcher not found: %ls\n", stub.c_str());
        return 1;
    }
    std::wstring cmdline = L"\"" + stub + L"\"";
    std::vector<wchar_t> cmdBuf(cmdline.begin(), cmdline.end());
    cmdBuf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    wchar_t selfPath[MAX_PATH];
    GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
    std::wstring workDir = fs::path(selfPath).parent_path().wstring();
    printf("[*] Launcher cwd for stub: %ls\n", workDir.c_str());
    if (!CreateProcessW(stub.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE, 0,
        nullptr, workDir.c_str(), &si, &pi)) {
        printf("[!] CreateProcessW failed: %lu\n", GetLastError());
        return 1;
    }
    printf("[*] Started official Discord launcher (pid=%lu)\n", pi.dwProcessId);
    CloseHandle(pi.hThread);

    DWORD phoenixPid = 0;
    for (int i = 0; i < 120; i++) {
        Sleep(500);
        if (IsPhoenixRunning(&phoenixPid)) {
            break;
        }
    }
    if (!phoenixPid) {
        printf("[!] Phoenix process did not appear\n");
        CloseHandle(pi.hProcess);
        return 1;
    }
    if (noInject) {
        printf("[*] Phoenix detected: pid=%lu. No injection requested.\n", phoenixPid);
        CloseHandle(pi.hProcess);
        PauseIfStandalone();
        return 0;
    }
    printf("[*] Phoenix detected: pid=%lu. Injecting...\n", phoenixPid);

    bool injected = false;
    for (int attempt = 1; attempt <= 40 && !injected; attempt++) {
        Sleep(300);
        if (InjectRunning(phoenixPid, dllPath)) {
            Sleep(400);
            if (InModuleList(phoenixPid)) {
                injected = true;
                printf("[+] 911drover.dll is in the Phoenix module list (pid=%lu)\n", phoenixPid);
            }
        }
    }
    if (injected) {
        bool logged = VerifyDllLoaded(phoenixPid);
        printf(logged ? "[+] DLL log confirmed\n" : "[*] DLL log not observed (dev fallback may apply)\n");
    } else {
        printf("[!] Injection failed after retries\n");
    }
    CloseHandle(pi.hProcess);
    PauseIfStandalone();
    return injected ? 0 : 2;
}

static int LaunchDirect(const std::wstring& exePath, const std::wstring& dllPath, bool noInject) {
    DWORD running = 0;
    if (IsPhoenixRunning(&running)) {
        printf("[!] Phoenix already running (pid=%lu). Close it first.\n", running);
        return 1;
    }
    if (!fs::exists(exePath)) {
        printf("[!] executable not found: %ls\n", exePath.c_str());
        return 1;
    }
    std::wstring cmdline = L"\"" + exePath + L"\"";
    std::vector<wchar_t> cmdBuf(cmdline.begin(), cmdline.end());
    cmdBuf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring workDir = fs::path(exePath).parent_path().wstring();
    if (!CreateProcessW(exePath.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE,
        CREATE_SUSPENDED, nullptr, workDir.c_str(), &si, &pi)) {
        printf("[!] CreateProcessW failed: %lu\n", GetLastError());
        return 1;
    }
    printf("[*] Started suspended: pid=%lu\n", pi.dwProcessId);

    if (!noInject) {
        size_t bytes = (dllPath.size() + 1) * sizeof(wchar_t);
        void* remote = VirtualAllocEx(pi.hProcess, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        bool ok = remote && WriteProcessMemory(pi.hProcess, remote, dllPath.c_str(), bytes, nullptr);
        auto loadLib = (LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
        if (ok && loadLib) {
            HANDLE t = CreateRemoteThread(pi.hProcess, nullptr, 0, loadLib, remote, 0, nullptr);
            if (t) {
                WaitForSingleObject(t, 15000);
                CloseHandle(t);
            } else {
                ok = false;
            }
        }
        if (!ok) {
            TerminateProcess(pi.hProcess, 1);
            printf("[!] Injection failed, process terminated\n");
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return 1;
        }
    }
    ResumeThread(pi.hThread);
    Sleep(1500);
    DWORD ec = 0;
    bool alive = GetExitCodeProcess(pi.hProcess, &ec) && ec == STILL_ACTIVE;
    printf(alive ? "[+] Process is alive (pid=%lu)\n" : "[!] Process exited (code=%lu)\n", pi.dwProcessId, ec);
    if (alive && !noInject) {
        bool logged = VerifyDllLoaded(pi.dwProcessId);
        bool inModules = InModuleList(pi.dwProcessId);
        printf(logged ? "[+] DLL log confirmed\n" : "[*] DLL log not observed\n");
        printf(inModules ? "[+] 911drover.dll present in module list\n" : "[!] 911drover.dll NOT in module list\n");
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    PauseIfStandalone();
    return alive ? 0 : 2;
}

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);

    bool attachMode = false;
    bool runLiveMode = false;
    bool directMode = false;
    bool stubMode = false;
    bool shellMode = false;
    bool watchMode = false;
    bool noInject = false;
    DWORD explicitPid = 0;
    std::wstring runTarget;
    std::wstring runArgs;
    for (int i = 1; i < argc; i++) {
        if (wcscmp(argv[i], L"--attach") == 0) {
            attachMode = true;
        } else if (wcscmp(argv[i], L"--pid") == 0 && i + 1 < argc) {
            explicitPid = (DWORD)wcstoul(argv[i + 1], nullptr, 10);
            attachMode = true;
        } else if (wcscmp(argv[i], L"--watch") == 0) {
            watchMode = true;
        } else if (wcscmp(argv[i], L"--direct") == 0) {
            directMode = true;
        } else if (wcscmp(argv[i], L"--stub") == 0) {
            stubMode = true;
        } else if (wcscmp(argv[i], L"--stub-create") == 0) {
            stubMode = true;
            shellMode = false;
        } else if (wcscmp(argv[i], L"--stub-shell") == 0) {
            shellMode = true;
        } else if (wcscmp(argv[i], L"--noinject") == 0) {
            noInject = true;
        } else if (wcscmp(argv[i], L"--nopause") == 0) {
            g_noPause = true;
        } else if ((wcscmp(argv[i], L"--run") == 0 || wcscmp(argv[i], L"--runlive") == 0) && i + 1 < argc) {
            runLiveMode = (wcscmp(argv[i], L"--runlive") == 0);
            runTarget = argv[i + 1];
            for (int j = i + 2; j < argc; j++) {
                if (!runArgs.empty()) {
                    runArgs += L" ";
                }
                runArgs += argv[j];
            }
            break;
        }
    }

    wchar_t selfPath[MAX_PATH];
    GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
    std::wstring dllPath = fs::path(selfPath).parent_path().wstring() + L"\\911drover.dll";
    if (!fs::exists(dllPath)) {
        printf("[!] 911drover.dll not found next to launcher: %ls\n", dllPath.c_str());
        return 1;
    }

    if (attachMode) {
        DWORD pid = explicitPid;
        if (pid == 0 && !IsPhoenixRunning(&pid)) {
            printf("[!] Phoenix (Discord.exe in phoenix-* folder) is not running\n");
            return 1;
        }
        printf("[*] Injecting into running process pid=%lu\n", pid);
        bool ok = InjectRunning(pid, dllPath);
        printf(ok ? "[+] Injected.\n" : "[!] Injection failed.\n");
        return ok ? 0 : 1;
    }

    if (!runTarget.empty()) {
        if (runLiveMode) {
            return LaunchDirect(runTarget, dllPath, noInject);
        }
        return LaunchDirect(runTarget, dllPath, noInject);
    }

    if (directMode) {
        std::wstring exe = FindPhoenixExe();
        if (exe.empty()) {
            printf("[!] Phoenix installation not found\n");
            return 1;
        }
        printf("[*] Phoenix exe: %ls\n", exe.c_str());
        return LaunchDirect(exe, dllPath, noInject);
    }

    if (watchMode) {
        return WatchAndInject(dllPath, noInject);
    }

    if (shellMode) {
        printf("[*] Mode: official launcher via shell + %s\n", noInject ? "NO INJECT" : "injection");
        return LaunchViaShellAndInject(dllPath, noInject);
    }
    printf("[*] Mode: official launcher via cmd + %s\n", noInject ? "NO INJECT" : "injection");
    return LaunchViaCmdAndInject(dllPath, noInject);
}
