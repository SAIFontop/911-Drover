#define NOMINMAX
#define _CRT_SECURE_NO_WARNINGS
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <string>
#include <unordered_map>
#include <mutex>
#include "logging.h"

#pragma comment(lib, "ws2_32.lib")

typedef int (WSAAPI *fn_sendto)(SOCKET, const char*, int, int, const struct sockaddr*, int);
typedef int (WSAAPI *fn_wsasendto)(SOCKET, LPWSABUF, DWORD, LPDWORD, DWORD, const struct sockaddr*, int,
    LPWSAOVERLAPPED, LPWSAOVERLAPPED_COMPLETION_ROUTINE);
typedef SOCKET (WSAAPI *fn_socket)(int, int, int);
typedef SOCKET (WSAAPI *fn_wsasocketw)(int, int, int, LPWSAPROTOCOL_INFOW, GROUP, DWORD);

static fn_sendto p_sendto = nullptr;
static fn_wsasendto p_wsasendto = nullptr;
static fn_socket p_socket = nullptr;
static fn_wsasocketw p_wsasocketw = nullptr;

struct Config {
    bool enabled = true;
    int triggerSize = 74;
    int sleepMs = 50;
    bool hookSockets = false;
    std::string packetFile;
};

static Config g_cfg;
static std::mutex g_cfgMtx;

struct SockState {
    int type = 0;
    bool udp = false;
    bool firstTriggered = false;
    int udpCount = 0;
    int extraSendFail = 0;
};

static std::unordered_map<unsigned long long, SockState> g_socks;
static std::mutex g_sockMtx;

static void LoadConfig();

static std::string GetBaseDir() {
    char base[MAX_PATH] = {0};
    DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", base, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        base[0] = 0;
    }
    return std::string(base) + "\\911Drover";
}

static std::string GetDllDir() {
    HMODULE hm = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCSTR)&LoadConfig, &hm);
    if (!hm) {
        return ".";
    }
    char self[MAX_PATH] = {0};
    DWORD sn = GetModuleFileNameA(hm, self, MAX_PATH);
    if (sn == 0 || sn >= MAX_PATH) {
        return ".";
    }
    std::string s(self);
    size_t slash = s.find_last_of("\\/");
    if (slash == std::string::npos) {
        return ".";
    }
    return s.substr(0, slash);
}

static void Trim(std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    if (a == std::string::npos) {
        s.clear();
        return;
    }
    s = s.substr(a, b - a + 1);
}

static std::string FindConfigPath() {
    std::string p1 = GetBaseDir() + "\\config.ini";
    if (GetFileAttributesA(p1.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return p1;
    }
    std::string p2 = GetDllDir() + "\\config.ini";
    if (GetFileAttributesA(p2.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return p2;
    }
    return p1;
}

static std::string FindPacketFile(const std::string& name) {
    if (name.empty()) {
        return "";
    }
    std::string p1 = GetBaseDir() + "\\" + name;
    if (GetFileAttributesA(p1.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return p1;
    }
    std::string p2 = GetDllDir() + "\\" + name;
    if (GetFileAttributesA(p2.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return p2;
    }
    return p1;
}

static void LoadConfig() {
    Config c;
    std::string path = FindConfigPath();
    FILE* f = nullptr;
    fopen_s(&f, path.c_str(), "r");
    if (f) {
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            std::string s(line);
            auto eq = s.find('=');
            if (eq == std::string::npos) {
                continue;
            }
            std::string k = s.substr(0, eq);
            std::string v = s.substr(eq + 1);
            Trim(k);
            Trim(v);
            if (k == "mode") {
                c.enabled = (v != "off");
            } else if (k == "trigger_size") {
                c.triggerSize = atoi(v.c_str());
            } else if (k == "sleep_ms") {
                c.sleepMs = atoi(v.c_str());
            } else if (k == "hook_sockets") {
                c.hookSockets = (v != "off");
            } else if (k == "packet_file") {
                c.packetFile = v;
            }
        }
        fclose(f);
    }
    std::lock_guard<std::mutex> lk(g_cfgMtx);
    g_cfg = c;
}

static void WriteDefaultConfig(const std::string& path) {
    FILE* f = nullptr;
    fopen_s(&f, path.c_str(), "w");
    if (!f) {
        return;
    }
    fprintf(f, "mode=direct\ntrigger_size=74\nsleep_ms=50\npacket_file=\n");
    fclose(f);
}

static void EnsureDefaultConfig() {
    std::string p1 = GetBaseDir() + "\\config.ini";
    if (GetFileAttributesA(p1.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return;
    }
    std::string p2 = GetDllDir() + "\\config.ini";
    if (GetFileAttributesA(p2.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return;
    }
    {
        FILE* f = nullptr;
        fopen_s(&f, p1.c_str(), "w");
        if (f) {
            fclose(f);
            WriteDefaultConfig(p1);
            return;
        }
    }
    WriteDefaultConfig(p2);
}

static void FormatAddr(const struct sockaddr* to, char* out, size_t outlen) {
    if (!to) {
        sprintf_s(out, outlen, "?");
        return;
    }
    if (to->sa_family == AF_INET) {
        const struct sockaddr_in* in = (const struct sockaddr_in*)to;
        const unsigned char* b = (const unsigned char*)&in->sin_addr;
        sprintf_s(out, outlen, "%u.%u.%u.%u:%u", b[0], b[1], b[2], b[3], (unsigned)ntohs(in->sin_port));
    } else if (to->sa_family == AF_INET6) {
        sprintf_s(out, outlen, "[ipv6]");
    } else {
        sprintf_s(out, outlen, "[family=%d]", (int)to->sa_family);
    }
}

static void ResolveSendto() {
    if (!p_sendto) {
        p_sendto = (fn_sendto)GetProcAddress(GetModuleHandleW(L"ws2_32.dll"), "sendto");
    }
}

static void HandleUdpSend(SOCKET s, int len, const struct sockaddr* to, int tolen) {
    ResolveSendto();
    char addr[96];
    FormatAddr(to, addr, sizeof(addr));

    Config cfg;
    {
        std::lock_guard<std::mutex> lk(g_cfgMtx);
        cfg = g_cfg;
    }

    bool doTrick = false;
    {
        std::lock_guard<std::mutex> lk(g_sockMtx);
        SockState& st = g_socks[(unsigned long long)s];
        if (!st.udp) {
            st.udp = true;
            Log("socket %llu: first UDP send", (unsigned long long)s);
        }
        if (st.udpCount < 30) {
            Log("UDP send #%d len=%d to=%s", st.udpCount, len, addr);
        }
        st.udpCount++;
        if (cfg.enabled && !st.firstTriggered && len == cfg.triggerSize) {
            st.firstTriggered = true;
            doTrick = true;
        }
    }

    if (doTrick) {
        Log("911 TRIGGER: len=%d to=%s (trigger_size=%d)", len, addr, cfg.triggerSize);
        std::string packetPath = FindPacketFile(cfg.packetFile);
        if (!packetPath.empty() && GetFileAttributesA(packetPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            FILE* pf = nullptr;
            fopen_s(&pf, packetPath.c_str(), "rb");
            if (pf) {
                unsigned char buf[2048];
                size_t n = fread(buf, 1, sizeof(buf), pf);
                fclose(pf);
                if (n > 0) {
                    int r = p_sendto(s, (const char*)buf, (int)n, 0, to, tolen);
                    Log("  sent packet file: %zu bytes, result=%d", n, r);
                }
            }
        }
        if (p_sendto) {
            char zero = 0;
            char one = 1;
            int r1 = p_sendto(s, &zero, 1, 0, to, tolen);
            int r2 = p_sendto(s, &one, 1, 0, to, tolen);
            if (r1 == SOCKET_ERROR || r2 == SOCKET_ERROR) {
                Log("  extra 0/1 sends failed: r1=%d r2=%d err=%d", r1, r2, WSAGetLastError());
            } else {
                Log("  extra 0/1 sends OK");
            }
        } else {
            Log("  WARNING: real sendto not resolved");
        }
        Sleep((DWORD)(cfg.sleepMs > 0 ? cfg.sleepMs : 0));
    }
}

static volatile LONG g_hitsSendto = 0;
static volatile LONG g_hitsWsasendto = 0;
static volatile LONG g_hitsSocket = 0;
static volatile LONG g_hitsWsasocketw = 0;

static int WSAAPI Hook_sendto(SOCKET s, const char* buf, int len, int flags, const struct sockaddr* to, int tolen) {
    if (InterlockedIncrement(&g_hitsSendto) <= 3) {
        Log("HOOK sendto enter len=%d", len);
    }
    if (!p_sendto) {
        p_sendto = (fn_sendto)GetProcAddress(GetModuleHandleW(L"ws2_32.dll"), "sendto");
    }
    HandleUdpSend(s, len, to, tolen);
    return p_sendto ? p_sendto(s, buf, len, flags, to, tolen) : SOCKET_ERROR;
}

static int WSAAPI Hook_WSASendTo(SOCKET s, LPWSABUF bufs, DWORD cnt, LPDWORD sent, DWORD flags,
    const struct sockaddr* to, int tolen, LPWSAOVERLAPPED ov, LPWSAOVERLAPPED_COMPLETION_ROUTINE cc) {
    if (InterlockedIncrement(&g_hitsWsasendto) <= 3) {
        Log("HOOK WSASendTo enter cnt=%lu", cnt);
    }
    if (!p_wsasendto) {
        p_wsasendto = (fn_wsasendto)GetProcAddress(GetModuleHandleW(L"ws2_32.dll"), "WSASendTo");
    }
    if (bufs && cnt > 0) {
        int total = 0;
        for (DWORD i = 0; i < cnt; i++) {
            total += (int)bufs[i].len;
        }
        HandleUdpSend(s, total, to, tolen);
    }
    return p_wsasendto ? p_wsasendto(s, bufs, cnt, sent, flags, to, tolen, ov, cc) : SOCKET_ERROR;
}

static SOCKET WSAAPI Hook_socket(int af, int type, int proto) {
    if (!p_socket) {
        p_socket = (fn_socket)GetProcAddress(GetModuleHandleW(L"ws2_32.dll"), "socket");
    }
    SOCKET s = p_socket ? p_socket(af, type, proto) : INVALID_SOCKET;
    if (s != INVALID_SOCKET) {
        std::lock_guard<std::mutex> lk(g_sockMtx);
        g_socks[(unsigned long long)s].type = type;
    }
    return s;
}

static SOCKET WSAAPI Hook_WSASocketW(int af, int type, int proto, LPWSAPROTOCOL_INFOW info, GROUP g, DWORD flags) {
    if (!p_wsasocketw) {
        p_wsasocketw = (fn_wsasocketw)GetProcAddress(GetModuleHandleW(L"ws2_32.dll"), "WSASocketW");
    }
    SOCKET s = p_wsasocketw ? p_wsasocketw(af, type, proto, info, g, flags) : INVALID_SOCKET;
    if (s != INVALID_SOCKET) {
        std::lock_guard<std::mutex> lk(g_sockMtx);
        g_socks[(unsigned long long)s].type = type;
    }
    return s;
}

struct HookEntry {
    const char* name;
    void* hook;
};

static HookEntry g_hooks[] = {
    {"sendto", (void*)&Hook_sendto},
    {"WSASendTo", (void*)&Hook_WSASendTo},
    {"socket", (void*)&Hook_socket},
    {"WSASocketW", (void*)&Hook_WSASocketW},
};

static std::unordered_map<DWORD, std::string> g_ws2OrdinalNames;

static void BuildWs2OrdinalNames() {
    HMODULE h = GetModuleHandleW(L"ws2_32.dll");
    if (!h) {
        return;
    }
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)h;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((BYTE*)h + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (dir.VirtualAddress == 0) {
        return;
    }
    IMAGE_EXPORT_DIRECTORY* exp = (IMAGE_EXPORT_DIRECTORY*)((BYTE*)h + dir.VirtualAddress);
    DWORD* names = (DWORD*)((BYTE*)h + exp->AddressOfNames);
    WORD* ords = (WORD*)((BYTE*)h + exp->AddressOfNameOrdinals);
    for (DWORD i = 0; i < exp->NumberOfNames; i++) {
        const char* n = (const char*)((BYTE*)h + names[i]);
        DWORD ord = exp->Base + ords[i];
        g_ws2OrdinalNames[ord] = n;
    }
}

static void PatchModule(HMODULE mod) {
    if (!mod) {
        return;
    }
    bool hookSockets = false;
    {
        std::lock_guard<std::mutex> lk(g_cfgMtx);
        hookSockets = g_cfg.hookSockets;
    }
    char modName[MAX_PATH] = {0};
    GetModuleFileNameA(mod, modName, MAX_PATH);
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)mod;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return;
    }
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((BYTE*)mod + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return;
    }
    IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0 || dir.Size == 0) {
        return;
    }
    IMAGE_IMPORT_DESCRIPTOR* imp = (IMAGE_IMPORT_DESCRIPTOR*)((BYTE*)mod + dir.VirtualAddress);
    bool patched = false;
    for (; imp->Name; imp++) {
        const char* dllName = (const char*)((BYTE*)mod + imp->Name);
        if (_stricmp(dllName, "ws2_32.dll") != 0) {
            continue;
        }
        IMAGE_THUNK_DATA* thunk = (IMAGE_THUNK_DATA*)((BYTE*)mod + imp->FirstThunk);
        IMAGE_THUNK_DATA* oft = imp->OriginalFirstThunk
            ? (IMAGE_THUNK_DATA*)((BYTE*)mod + imp->OriginalFirstThunk)
            : thunk;
        bool debugNames = (strstr(modName, "udp-test") != nullptr);
        for (int i = 0; thunk->u1.Function; i++, thunk++, oft++) {
            const char* hookName = nullptr;
            std::string ordinalName;
            if (oft->u1.Ordinal & IMAGE_ORDINAL_FLAG) {
                DWORD ord = (DWORD)(oft->u1.Ordinal & 0xFFFF);
                if (g_ws2OrdinalNames.empty()) {
                    BuildWs2OrdinalNames();
                }
                auto it = g_ws2OrdinalNames.find(ord);
                if (it == g_ws2OrdinalNames.end()) {
                    continue;
                }
                ordinalName = it->second;
                hookName = ordinalName.c_str();
            } else {
                IMAGE_IMPORT_BY_NAME* name = (IMAGE_IMPORT_BY_NAME*)((BYTE*)mod + oft->u1.AddressOfData);
                hookName = (const char*)name->Name;
            }
            if (debugNames) {
                Log("  iat[%d] name=%s", i, hookName);
            }
            for (HookEntry& h : g_hooks) {
                if (!hookSockets && (strcmp(h.name, "socket") == 0 || strcmp(h.name, "WSASocketW") == 0)) {
                    continue;
                }
                if (_stricmp(hookName, h.name) == 0) {
                    if ((void*)thunk->u1.Function != h.hook) {
                        DWORD oldProt = 0;
                        if (VirtualProtect(&thunk->u1.Function, sizeof(void*), PAGE_READWRITE, &oldProt)) {
                            thunk->u1.Function = (ULONGLONG)h.hook;
                            VirtualProtect(&thunk->u1.Function, sizeof(void*), oldProt, &oldProt);
                            patched = true;
                            Log("  patched %s in %s", h.name, modName);
                        } else {
                            Log("WARN: VirtualProtect IAT failed in %p (err=%lu)", mod, GetLastError());
                        }
                    }
                }
            }
        }
    }
    if (patched) {
        Log("IAT patched in module base=%p", mod);
    }
}
static DWORD WINAPI Worker(LPVOID) {

    Sleep(300);
    LogInit();
    EnsureDefaultConfig();
    LoadConfig();
    Log("911drover worker started (pid=%lu)", GetCurrentProcessId());

    while (true) {
        LoadConfig();
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
        if (snap != INVALID_HANDLE_VALUE) {
            MODULEENTRY32W me;
            me.dwSize = sizeof(me);
            if (Module32FirstW(snap, &me)) {
                do {
                    PatchModule((HMODULE)me.modBaseAddr);
                } while (Module32NextW(snap, &me));
            }
            CloseHandle(snap);
        }
        Sleep(500);
    }
    return 0;
}

static void WriteProbe(HMODULE self, const char* tag) {
    char selfPath[MAX_PATH] = {0};
    GetModuleFileNameA(self, selfPath, MAX_PATH);
    std::string p(selfPath);
    auto slash = p.find_last_of("\\/");
    if (slash == std::string::npos) {
        return;
    }
    p = p.substr(0, slash + 1);
    p += "911probe-" + std::to_string(GetCurrentProcessId()) + ".log";
    HANDLE hf = CreateFileA(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(hf, tag, (DWORD)strlen(tag), &w, nullptr);
        CloseHandle(hf);
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        char exePath[MAX_PATH] = {0};
        GetModuleFileNameA(nullptr, exePath, MAX_PATH);
        LogInit();
        Log("911drover.dll loaded into: %s", exePath);
        HANDLE t = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
        if (t) {
            CloseHandle(t);
        }
    }
    return TRUE;
}
