#include "logging.h"
#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>

static char g_logPath[MAX_PATH] = {0};

static bool TryPath(const char* p) {
    FILE* f = nullptr;
    fopen_s(&f, p, "a");
    if (f) {
        fclose(f);
        return true;
    }
    return false;
}

void LogInit() {
    if (g_logPath[0]) {
        return;
    }
    char path[MAX_PATH];

    char base[MAX_PATH] = {0};
    DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", base, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        char dir[MAX_PATH];
        sprintf_s(dir, "%s\\911Drover", base);
        CreateDirectoryA(dir, nullptr);
        sprintf_s(dir, "%s\\911Drover\\logs", base);
        CreateDirectoryA(dir, nullptr);
        sprintf_s(path, "%s\\911Drover\\logs\\911drover.log", base);
        if (TryPath(path)) {
            strcpy_s(g_logPath, path);
            return;
        }
    }

    char tmp[MAX_PATH] = {0};
    DWORD tn = GetEnvironmentVariableA("TEMP", tmp, MAX_PATH);
    if (tn > 0 && tn < MAX_PATH) {
        sprintf_s(path, "%s\\911drover.log", tmp);
        if (TryPath(path)) {
            strcpy_s(g_logPath, path);
            return;
        }
    }

    HMODULE hm = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCSTR)&LogInit, &hm);
    if (hm) {
        char self[MAX_PATH] = {0};
        DWORD sn = GetModuleFileNameA(hm, self, MAX_PATH);
        if (sn > 0 && sn < MAX_PATH) {
            std::string s(self);
            size_t slash = s.find_last_of("\\/");
            if (slash != std::string::npos) {
                sprintf_s(path, "%s\\911drover.log", s.substr(0, slash).c_str());
                if (TryPath(path)) {
                    strcpy_s(g_logPath, path);
                    return;
                }
            }
        }
    }
}

void Log(const char* fmt, ...) {
    if (!g_logPath[0]) {
        LogInit();
    }
    if (!g_logPath[0]) {
        return;
    }
    char msg[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    SYSTEMTIME st;
    GetLocalTime(&st);

    FILE* f = nullptr;
    fopen_s(&f, g_logPath, "a");
    if (!f) {
        return;
    }
    fprintf(f, "[%04d-%02d-%02d %02d:%02d:%02d.%03d] pid=%lu tid=%lu ",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
        GetCurrentProcessId(), GetCurrentThreadId());
    fprintf(f, "%s\n", msg);
    fclose(f);
}
