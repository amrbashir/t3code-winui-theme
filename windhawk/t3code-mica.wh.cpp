// ==WindhawkMod==
// @id              t3code-mica
// @name            T3 Code Mica
// @description     Gives T3 Code's window a real Windows 11 Mica / Acrylic backdrop
// @version         2.0
// @author          amrbashir
// @include         T3 Code.exe
// @include         T3 Code (Beta).exe
// @architecture    x86-64
// @compilerOptions -ldwmapi
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# T3 Code Mica

T3 Code creates its window with an opaque background (`#000000` / `#ffffff`)
and no `backgroundMaterial`, so Chromium paints a solid fill under the page and
no theme can show the Windows 11 backdrop through it.

This mod fixes that in T3 Code's main (browser) process, without touching any
file on disk:

1. It hooks `ReadFile` and, when T3 Code loads its main-process script from
   `resources\app.asar`, rewrites a few bytes in memory (same length, so the
   archive offsets stay valid):
   - the window background color becomes fully transparent;
   - the main window is created with Electron's `backgroundMaterial`.
2. It keeps the DWM backdrop attribute pinned to the chosen material.

Pair it with a T3 Code theme whose backgrounds are transparent or
semi-transparent, otherwise the page itself still covers the backdrop.

Changes apply when T3 Code starts, so restart T3 Code after enabling the mod or
changing the material. The backdrop follows normal Windows rules: it shows
while the window is active and turns solid when it loses focus.

For testing, set the `T3MICA_LOG` environment variable to a file path before
starting T3 Code and the mod appends what it patched to that file.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- backdrop: mica
  $name: Backdrop material
  $options:
  - mica: Mica
  - tabbed: Mica Alt (tabbed)
  - acrylic: Acrylic
*/
// ==/WindhawkModSettings==

#include <dwmapi.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <string>
#include <string_view>

#ifndef DWMWA_SYSTEMBACKDROP_TYPE
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif

struct {
    DWORD dwmBackdrop;           // DWM_SYSTEMBACKDROP_TYPE
    const char* electronName;    // Electron backgroundMaterial value
} g_settings;

std::atomic<bool> g_scriptPatched{false};

// Wh_Log, plus an optional log file named by the T3MICA_LOG environment
// variable (handy for testing without a debug-output viewer).
#define Log(fmt, ...)                 \
    do {                              \
        Wh_Log(fmt, ##__VA_ARGS__);   \
        LogFile(fmt, ##__VA_ARGS__);  \
    } while (0)

template <typename... Args>
static void LogFile(const wchar_t* fmt, Args... args) {
    wchar_t path[MAX_PATH];
    if (!GetEnvironmentVariableW(L"T3MICA_LOG", path, MAX_PATH)) {
        return;
    }
    wchar_t line[1024];
    int n = _snwprintf_s(line, _TRUNCATE, fmt, args...);
    if (n < 0) {
        n = (int)wcslen(line);
    }
    char utf8[4096];
    int m = WideCharToMultiByte(CP_UTF8, 0, line, n, utf8, sizeof(utf8) - 2,
                                nullptr, nullptr);
    utf8[m++] = '\n';
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD w;
        WriteFile(f, utf8, m, &w, nullptr);
        CloseHandle(f);
    }
}

// ---------------------------------------------------------------------------
// In-memory patch of T3 Code's main-process script

struct Patch {
    std::string_view find;
    std::string replace;  // padded with spaces to find.size()
    const char* label;
};

static size_t ApplyPatch(char* buf, size_t len, const Patch& p) {
    if (p.replace.size() > p.find.size()) {
        Log(L"patch %S is longer than its target, skipped", p.label);
        return 0;
    }
    std::string repl = p.replace;
    repl.append(p.find.size() - repl.size(), ' ');

    size_t count = 0;
    char* end = buf + len;
    std::boyer_moore_horspool_searcher searcher(p.find.begin(), p.find.end());
    for (char* it = buf;;) {
        auto [first, last] = searcher(it, end);
        if (first == end) {
            break;
        }
        memcpy(first, repl.data(), repl.size());
        it = last;
        count++;
    }
    Log(L"patch %S: %u hit(s)", p.label, (unsigned)count);
    return count;
}

static void PatchMainScript(char* buf, size_t len) {
    std::string material = std::string("backgroundMaterial: \"") +
                           g_settings.electronName + "\",";

    const Patch patches[] = {
        {
            // Used for the BrowserWindow backgroundColor, for
            // setBackgroundColor() on every appearance change, and for the
            // splash page body. ARGB, fully transparent.
            R"(return shouldUseDarkColors ? "#000000" : "#ffffff";)",
            R"(return "#00000000";)",
            "background-color",
        },
        {
            // A macOS-only spread inside the main window options; reuse its
            // bytes to request the Windows 11 backdrop material.
            R"(...environment.platform === "darwin" ? { disableAutoHideCursor: true } : {},)",
            material,
            "background-material",
        },
    };

    size_t hits = 0;
    for (const auto& p : patches) {
        hits += ApplyPatch(buf, len, p);
    }
    if (hits) {
        g_scriptPatched = true;
    }
}

static bool IsAppAsarHandle(HANDLE file) {
    wchar_t path[MAX_PATH * 2];
    DWORD n = GetFinalPathNameByHandleW(file, path, ARRAYSIZE(path),
                                        FILE_NAME_NORMALIZED);
    if (n == 0 || n >= ARRAYSIZE(path)) {
        return false;
    }
    constexpr std::wstring_view suffix = L"\\resources\\app.asar";
    std::wstring_view p(path, n);
    if (p.size() < suffix.size()) {
        return false;
    }
    auto tail = p.substr(p.size() - suffix.size());
    return std::equal(tail.begin(), tail.end(), suffix.begin(), suffix.end(),
                      [](wchar_t a, wchar_t b) {
                          return towlower(a) == towlower(b);
                      });
}

using ReadFile_t = decltype(&ReadFile);
ReadFile_t ReadFile_Original;

BOOL WINAPI ReadFile_Hook(HANDLE hFile,
                          LPVOID lpBuffer,
                          DWORD nNumberOfBytesToRead,
                          LPDWORD lpNumberOfBytesRead,
                          LPOVERLAPPED lpOverlapped) {
    BOOL ok = ReadFile_Original(hFile, lpBuffer, nNumberOfBytesToRead,
                                lpNumberOfBytesRead, lpOverlapped);

    // main.cjs is several MB and read in one go; ignore everything small.
    if (ok && !g_scriptPatched && lpBuffer && lpNumberOfBytesRead &&
        *lpNumberOfBytesRead >= (1u << 20) && IsAppAsarHandle(hFile)) {
        DWORD err = GetLastError();
        Log(L"app.asar read of %u bytes", (unsigned)*lpNumberOfBytesRead);
        PatchMainScript((char*)lpBuffer, *lpNumberOfBytesRead);
        SetLastError(err);
    }

    return ok;
}

// ---------------------------------------------------------------------------
// Keep the DWM backdrop pinned (Electron/Chromium may reset it).

static bool IsMainAppWindow(HWND hwnd) {
    if (!hwnd || GetAncestor(hwnd, GA_ROOT) != hwnd) {
        return false;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId()) {
        return false;
    }
    wchar_t cls[64];
    if (!GetClassNameW(hwnd, cls, ARRAYSIZE(cls)) ||
        wcscmp(cls, L"Chrome_WidgetWin_1") != 0) {
        return false;
    }
    LONG style = GetWindowLongW(hwnd, GWL_STYLE);
    return (style & WS_THICKFRAME) && (style & WS_CAPTION);
}

using DwmSetWindowAttribute_t = decltype(&DwmSetWindowAttribute);
DwmSetWindowAttribute_t DwmSetWindowAttribute_Original;

HRESULT WINAPI DwmSetWindowAttribute_Hook(HWND hwnd,
                                          DWORD attr,
                                          LPCVOID data,
                                          DWORD size) {
    if (attr == DWMWA_SYSTEMBACKDROP_TYPE && g_scriptPatched &&
        IsMainAppWindow(hwnd)) {
        DWORD backdrop = g_settings.dwmBackdrop;
        return DwmSetWindowAttribute_Original(hwnd, attr, &backdrop,
                                              sizeof(backdrop));
    }
    return DwmSetWindowAttribute_Original(hwnd, attr, data, size);
}

// ---------------------------------------------------------------------------

static void LoadSettings() {
    PCWSTR backdrop = Wh_GetStringSetting(L"backdrop");
    if (wcscmp(backdrop, L"tabbed") == 0) {
        g_settings = {4, "tabbed"};
    } else if (wcscmp(backdrop, L"acrylic") == 0) {
        g_settings = {3, "acrylic"};
    } else {
        g_settings = {2, "mica"};
    }
    Wh_FreeStringSetting(backdrop);
}

static bool IsBrowserProcess() {
    // Chromium child processes carry --type=; T3 Code's backend runs the same
    // exe as plain Node via ELECTRON_RUN_AS_NODE.
    if (wcsstr(GetCommandLineW(), L"--type=")) {
        return false;
    }
    wchar_t v[8];
    if (GetEnvironmentVariableW(L"ELECTRON_RUN_AS_NODE", v, ARRAYSIZE(v))) {
        return false;
    }
    return true;
}

BOOL Wh_ModInit() {
    if (!IsBrowserProcess()) {
        return FALSE;
    }

    LoadSettings();
    Log(L"Init, material=%S", g_settings.electronName);

    HMODULE kernelBase = GetModuleHandleW(L"kernelbase.dll");
    Wh_SetFunctionHook((void*)GetProcAddress(kernelBase, "ReadFile"),
                       (void*)ReadFile_Hook, (void**)&ReadFile_Original);

    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (dwm) {
        Wh_SetFunctionHook(
            (void*)GetProcAddress(dwm, "DwmSetWindowAttribute"),
            (void*)DwmSetWindowAttribute_Hook,
            (void**)&DwmSetWindowAttribute_Original);
    }

    return TRUE;
}

void Wh_ModSettingsChanged() {
    LoadSettings();
}

void Wh_ModUninit() {
    Wh_Log(L"Uninit");
}
