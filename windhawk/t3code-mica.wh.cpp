// ==WindhawkMod==
// @id              t3code-mica
// @name            T3 Code Mica
// @description     Gives T3 Code's window a real Windows 11 Mica / Acrylic backdrop
// @version         1.0
// @author          amrbashir
// @include         T3 Code.exe
// @include         T3 Code (Beta).exe
// @architecture    x86-64
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# T3 Code Mica

T3 Code creates its window with an opaque background (`#000000` / `#ffffff`)
and no `backgroundMaterial`, so Chromium paints a solid fill under the page and
no theme can show the Windows 11 backdrop through it.

This mod fixes that in T3 Code's main (browser) process, without touching any
file on disk:

It hooks `ReadFile` and, when T3 Code loads its main-process script from
`resources\app.asar`, rewrites a few bytes in memory (same length, so the
archive offsets stay valid):
- the window background color becomes fully transparent;
- the main window is created with Electron's `backgroundMaterial`.

Pair it with a T3 Code theme whose backgrounds are transparent or
semi-transparent, otherwise the page itself still covers the backdrop.

Changes apply when T3 Code starts, so restart T3 Code after enabling the mod or
changing the material. The backdrop follows normal Windows rules: it shows
while the window is active and turns solid when it loses focus.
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

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <string>
#include <string_view>

const char* g_material;  // Electron backgroundMaterial value

std::atomic<bool> g_scriptPatched{false};

// ---------------------------------------------------------------------------
// In-memory patch of T3 Code's main-process script

struct Patch {
    std::string_view find;
    std::string replace;  // padded with spaces to find.size()
    const char* label;
};

static size_t ApplyPatch(char* buf, size_t len, const Patch& p) {
    if (p.replace.size() > p.find.size()) {
        Wh_Log(L"patch %S is longer than its target, skipped", p.label);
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
    Wh_Log(L"patch %S: %u hit(s)", p.label, (unsigned)count);
    return count;
}

static void PatchMainScript(char* buf, size_t len) {
    std::string material = std::string("backgroundMaterial: \"") +
                           g_material + "\",";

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
        Wh_Log(L"app.asar read of %u bytes", (unsigned)*lpNumberOfBytesRead);
        PatchMainScript((char*)lpBuffer, *lpNumberOfBytesRead);
        SetLastError(err);
    }

    return ok;
}

// ---------------------------------------------------------------------------

static void LoadSettings() {
    PCWSTR backdrop = Wh_GetStringSetting(L"backdrop");
    if (wcscmp(backdrop, L"tabbed") == 0) {
        g_material = "tabbed";
    } else if (wcscmp(backdrop, L"acrylic") == 0) {
        g_material = "acrylic";
    } else {
        g_material = "mica";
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
    Wh_Log(L"Init, material=%S", g_material);

    HMODULE kernelBase = GetModuleHandleW(L"kernelbase.dll");
    Wh_SetFunctionHook((void*)GetProcAddress(kernelBase, "ReadFile"),
                       (void*)ReadFile_Hook, (void**)&ReadFile_Original);


    return TRUE;
}

void Wh_ModSettingsChanged() {
    LoadSettings();
}

void Wh_ModUninit() {
    Wh_Log(L"Uninit");
}
