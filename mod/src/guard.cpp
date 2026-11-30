// harden1 (bd174, 30 Nov): start-up safety and plain messages for players.
//
// Player reports (GitHub #1, #7, #8, #10) were all the same shape: the game came up flat and nobody could
// tell why without the log. This file holds the pieces that make start-up safer and say what went wrong:
//   - a notice window: a small always-on-top box over the game (the game runs windowed, so it shows on the
//     monitor and in Virtual Desktop's desktop view) with a one-line reason, e.g. "VR didn't start: ...".
//     It never takes focus, a click hides it, and it goes by itself after 90 s or when VR starts.
//   - start steps that remember a crash: a risky step writes "running" to bin\fc3vr-state.ini before it
//     starts and "done" after. If the game died during it, the next start skips it and says so.
//   - the last run's stage ("loading", "game window", "vr", "exited"), so the log says where a run died.
//   - the headset's recommended size from the last good run, so the early headset query (issue #10's crash
//     point) is only needed once.
//   - names for the mod's own threads, so a crash line says whose thread it was.
//   - a look through bin for other copies of the mod and other mods' DLLs, and at which overlays loaded.
#define FC3VR_SETTINGS_IMPL  // the state file is its own small ini, not fc3vr.ini's in-memory copy
#include <windows.h>
#include <psapi.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <ctype.h>

#include "fc3vr.h"

namespace {
wchar_t s_state[MAX_PATH];  // bin\fc3vr-state.ini (or the log's fallback folder)

void W(const wchar_t *sec, const wchar_t *key, const wchar_t *val) {
    if (s_state[0]) WritePrivateProfileStringW(sec, key, val, s_state);
}
void R(const wchar_t *sec, const wchar_t *key, wchar_t *out, DWORD n) {
    out[0] = 0;
    if (s_state[0]) GetPrivateProfileStringW(sec, key, L"", out, n, s_state);
}
void Wide(const char *s, wchar_t *out, int n) { MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n); }

// ---- thread names ----
struct Named { DWORD tid; const char *name; };
Named s_names[24];
LONG s_nNames;

// ---- notice window ----
CRITICAL_SECTION s_noticeLock;
INIT_ONCE s_noticeOnce = INIT_ONCE_STATIC_INIT;
volatile LONG s_noticeInit;
BOOL CALLBACK InitNoticeLock(PINIT_ONCE, PVOID, PVOID *) {
    InitializeCriticalSection(&s_noticeLock);
    s_noticeInit = 1;
    return TRUE;
}
char s_lines[4][200];
int s_nLines;
HWND s_wnd;
HANDLE s_noticeThread;
DWORD s_shownAt;
const UINT kMsgUpdate = WM_APP + 1, kMsgHide = WM_APP + 2;
const int kW = 980;

HWND GameWindow() {
    HWND w = FindWindowW(L"Nomad", nullptr);  // the game's own window class (res.cpp)
    DWORD pid = 0;
    if (w) GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId() ? w : nullptr;
}

void Place() {
    int lines = s_nLines ? s_nLines : 1;
    int h = 44 + lines * 30;
    HMONITOR mon = MonitorFromWindow(GameWindow(), MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(mon, &mi);
    int x = (mi.rcWork.left + mi.rcWork.right - kW) / 2, y = mi.rcWork.top + 40;
    SetWindowPos(s_wnd, HWND_TOPMOST, x, y, kW, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(s_wnd, nullptr, TRUE);
}

LRESULT CALLBACK NoticeProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(120, 16, 40)), edge = CreateSolidBrush(RGB(255, 60, 170));
        FillRect(dc, &rc, bg);
        FrameRect(dc, &rc, edge);
        DeleteObject(bg), DeleteObject(edge);
        SetBkMode(dc, TRANSPARENT);
        HFONT big = CreateFontW(-22, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        HFONT txt = CreateFontW(-19, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        HGDIOBJ old = SelectObject(dc, big);
        SetTextColor(dc, RGB(255, 230, 120));
        RECT t = {16, 8, rc.right - 16, 38};
        DrawTextW(dc, L"Blood Dragon VR   (click to hide; details in bin\\fc3vr.log)", -1, &t, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        SelectObject(dc, txt);
        SetTextColor(dc, RGB(255, 255, 255));
        EnterCriticalSection(&s_noticeLock);
        for (int i = 0; i < s_nLines; ++i) {
            wchar_t ws[200];
            Wide(s_lines[i], ws, 200);
            RECT r = {16, 40 + i * 30, rc.right - 16, 40 + i * 30 + 30};
            DrawTextW(dc, ws, -1, &r, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        LeaveCriticalSection(&s_noticeLock);
        SelectObject(dc, old);
        DeleteObject(big), DeleteObject(txt);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: ShowWindow(w, SW_HIDE); return 0;
    case WM_TIMER:
        if (IsWindowVisible(w) && GetTickCount() - s_shownAt > 90000) ShowWindow(w, SW_HIDE);
        else if (IsWindowVisible(w)) SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return 0;
    }
    if (m == kMsgUpdate) { s_shownAt = GetTickCount(); Place(); return 0; }
    if (m == kMsgHide) { ShowWindow(w, SW_HIDE); return 0; }
    return DefWindowProcW(w, m, wp, lp);
}

DWORD WINAPI NoticeThread(LPVOID) {
    GuardNameThread("notice window");
    WNDCLASSW wc = {};
    wc.lpfnWndProc = NoticeProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = L"BloodDragonVRNotice";
    RegisterClassW(&wc);
    s_wnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Blood Dragon VR",
                            WS_POPUP, 0, 0, kW, 80, nullptr, nullptr, wc.hInstance, nullptr);
    if (!s_wnd) return 0;
    SetTimer(s_wnd, 1, 2000, nullptr);
    PostMessageW(s_wnd, kMsgUpdate, 0, 0);  // the line(s) that started this thread
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    return 0;
}
}  // namespace

// ---- thread names ----
void GuardNameThread(const char *name) {
    LONG i = InterlockedIncrement(&s_nNames) - 1;
    if (i < (LONG)(sizeof s_names / sizeof s_names[0])) s_names[i].name = name, s_names[i].tid = GetCurrentThreadId();
}
const char *GuardThreadName(DWORD tid) {
    LONG n = s_nNames < 24 ? s_nNames : 24;
    for (LONG i = 0; i < n; ++i)
        if (s_names[i].tid == tid && s_names[i].name) return s_names[i].name;
    return nullptr;
}

// ---- notice ----
void Notice(const char *fmt, ...) {
    char line[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    Log("notice: %s", line);
    wchar_t ini[MAX_PATH];
    IniPath(ini);
    if (!GetPrivateProfileIntW(L"vr", L"Notices", 1, ini)) return;  // [vr] Notices=0: log only
    InitOnceExecuteOnce(&s_noticeOnce, InitNoticeLock, nullptr, nullptr);
    EnterCriticalSection(&s_noticeLock);
    bool dup = false;
    for (int i = 0; i < s_nLines; ++i) dup |= !strcmp(s_lines[i], line);
    if (!dup) {
        if (s_nLines == 4) memmove(s_lines[0], s_lines[1], sizeof s_lines[0] * 3), s_nLines = 3;
        strcpy(s_lines[s_nLines++], line);
    }
    // The box has its own thread (made the first time), so the caller, often the render thread, never waits.
    if (!s_noticeThread) s_noticeThread = CreateThread(nullptr, 0, NoticeThread, nullptr, 0, nullptr);
    else if (s_wnd) PostMessageW(s_wnd, kMsgUpdate, 0, 0);
    LeaveCriticalSection(&s_noticeLock);
}

void NoticeClear() {
    if (!s_noticeInit || !s_wnd) return;
    EnterCriticalSection(&s_noticeLock);
    s_nLines = 0;
    LeaveCriticalSection(&s_noticeLock);
    PostMessageW(s_wnd, kMsgHide, 0, 0);
}

// ---- state file: stages, steps, remembered headset size ----
void GuardStart(const wchar_t *logPath, const char *build) {
    wcscpy(s_state, logPath);
    wchar_t *slash = wcsrchr(s_state, L'\\');
    wcscpy(slash ? slash + 1 : s_state, L"fc3vr-state.ini");
    wchar_t prev[64], prevBuild[64];
    R(L"run", L"Stage", prev, 64);
    R(L"run", L"Build", prevBuild, 64);
    if (prev[0] && wcscmp(prev, L"exited"))
        Log("start: the last run (%ls) ended during \"%ls\" without the game closing normally (a crash, a forced close or the "
            "PC turning off)", prevBuild[0] ? prevBuild : L"?", prev);
    // Steps left "running" died with the game: they're skipped from now on (each says what that means).
    static const wchar_t *const kSteps[] = {L"EarlySize"};
    for (const wchar_t *s : kSteps) {
        wchar_t v[16];
        R(L"steps", s, v, 16);
        if (!wcscmp(v, L"running")) {
            W(L"steps", s, L"crashed");
            Log("start: the last run died during the step \"%ls\"; it is skipped from now on (delete bin\\fc3vr-state.ini to try it again)", s);
        }
    }
    wchar_t wb[64];
    Wide(build, wb, 64);
    W(L"run", L"Build", wb);
    W(L"run", L"Stage", L"loading");
    // check1 (bd175): how this run goes, for Setup's "Check my PC"
    W(L"run", L"ReachedVR", L"0");
    W(L"run", L"Why", L"");
    W(L"run", L"Overlays", L"");
}

void GuardNote(const char *key, const char *val) {
    static char last[3][240];  // only write when it changes (the retry sets the same reason every 5 s)
    int i = !strcmp(key, "ReachedVR") ? 0 : !strcmp(key, "Why") ? 1 : 2;
    if (!strcmp(last[i], val)) return;
    snprintf(last[i], sizeof last[i], "%s", val);
    wchar_t wk[32], wv[240];
    Wide(key, wk, 32);
    Wide(val, wv, 240);
    W(L"run", wk, wv);
}

void GuardStage(const char *stage) {
    wchar_t w[64];
    Wide(stage, w, 64);
    W(L"run", L"Stage", w);
}

bool GuardStepBegin(const char *step) {
    wchar_t w[32], v[16];
    Wide(step, w, 32);
    R(L"steps", w, v, 16);
    if (!wcscmp(v, L"crashed")) return false;
    W(L"steps", w, L"running");
    return true;
}

void GuardStepEnd(const char *step) {
    wchar_t w[32];
    Wide(step, w, 32);
    W(L"steps", w, L"done");
}

bool GuardHeadsetSize(const wchar_t *runtime, UINT *w, UINT *h) {
    wchar_t rt[MAX_PATH], v[16];
    R(L"headset", L"Runtime", rt, MAX_PATH);
    if (!runtime || _wcsicmp(rt, runtime)) return false;  // another runtime (another headset?): ask it again
    R(L"headset", L"Width", v, 16);
    *w = (UINT)_wtoi(v);
    R(L"headset", L"Height", v, 16);
    *h = (UINT)_wtoi(v);
    return *w >= 256 && *h >= 256 && *w <= 8192 && *h <= 8192;
}

void GuardSetHeadsetSize(const wchar_t *runtime, UINT w, UINT h) {
    UINT ow = 0, oh = 0;
    if (GuardHeadsetSize(runtime, &ow, &oh) && ow == w && oh == h) return;
    wchar_t v[16];
    W(L"headset", L"Runtime", runtime ? runtime : L"");
    swprintf(v, 16, L"%u", w), W(L"headset", L"Width", v);
    swprintf(v, 16, L"%u", h), W(L"headset", L"Height", v);
    if (ow) Log("res: remembered headset size changed from %ux%u to %ux%u", ow, oh, w, h);
}

// ---- other copies of the mod, other mods' DLLs, overlays ----
static bool ReadAll(const wchar_t *p, char **out, DWORD *n) {
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(f, nullptr);
    if (size == INVALID_FILE_SIZE || size > (64u << 20)) return CloseHandle(f), false;
    char *b = (char *)HeapAlloc(GetProcessHeap(), 0, size + 1);
    DWORD got = 0;
    bool ok = b && ReadFile(f, b, size, &got, nullptr) && got == size;
    CloseHandle(f);
    if (!ok) return b && HeapFree(GetProcessHeap(), 0, b), false;
    b[size] = 0;
    *out = b, *n = size;
    return true;
}

static const char *Find(const char *b, DWORD n, const char *s) {
    size_t k = strlen(s);
    for (DWORD i = 0; i + k <= n; ++i)
        if (b[i] == s[0] && !memcmp(b + i, s, k)) return b + i;
    return nullptr;
}

void GuardScanBin(HMODULE self, const char *build) {
    wchar_t dir[MAX_PATH], selfPath[MAX_PATH];
    GetModuleFileNameW(self, selfPath, MAX_PATH);
    wcscpy(dir, selfPath);
    wchar_t *slash = wcsrchr(dir, L'\\');
    if (!slash) return;
    slash[1] = 0;
    // The names Windows lets a game folder DLL stand in for. Ours shows "fc3vr phase6 <build>" in its log text.
    static const wchar_t *const kNames[] = {L"version.dll", L"dinput8.dll", L"dxgi.dll", L"d3d11.dll", L"d3d9.dll", L"winmm.dll",
                                            L"dsound.dll", L"xinput1_3.dll", L"xinput9_1_0.dll", L"wininet.dll", L"winhttp.dll"};
    for (const wchar_t *n : kNames) {
        wchar_t p[MAX_PATH];
        wcscpy(p, dir), wcscat(p, n);
        if (!_wcsicmp(p, selfPath) || GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) continue;
        char *b = nullptr;
        DWORD len = 0;
        if (!ReadAll(p, &b, &len)) {
            Log("bin: %ls is there but can't be read (in use, or blocked by antivirus?)", n);
            continue;
        }
        if (const char *m = Find(b, len, "fc3vr phase6 ")) {
            char other[64] = {};
            for (int i = 0; i < 63 && m[13 + i] && m[13 + i] != ' '; ++i) other[i] = m[13 + i];
            bool same = !strcmp(other, build);
            Log("bin: another copy of this mod is in bin as %ls (build %s%s); only one copy runs", n, other, same ? ", the same" : "");
            if (!same) Notice("Two different builds of the mod are in bin (%s and %ls = %s). Run Setup again to tidy up.", build, n, other);
        } else {
            Log("bin: another mod's file is in bin: %ls (%lu bytes). If the game crashes or stays flat, try without it.", n, (unsigned long)len);
        }
        HeapFree(GetProcessHeap(), 0, b);
    }
}

void GuardLogOverlays() {
    HMODULE mods[512];
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return;
    // Programs that put themselves into every game: overlays, recorders, frame-rate tools. Most are fine,
    // but they hook the same Direct3D calls the mod does, so they're named in the log.
    static const char *const kKnown[][2] = {
        {"gameoverlayrenderer", "Steam overlay"}, {"overlay", "an overlay"}, {"rtsshooks", "RivaTuner / MSI Afterburner"},
        {"discordhook", "Discord overlay"}, {"graphics-hook", "OBS game capture"}, {"nvspcap", "NVIDIA overlay / ShadowPlay"},
        {"reshade", "ReShade"}, {"fraps", "Fraps"}, {"action_x86", "Mirillis Action"}, {"bdcamvk", "Bandicam"},
        {"medal-hook", "Medal"}, {"xsplit", "XSplit"}, {"hooks32", "a hook DLL"}};
    int named = 0;
    char list[240] = "";
    for (DWORD i = 0; i < need / sizeof(HMODULE) && i < 512; ++i) {
        char path[MAX_PATH], low[MAX_PATH];
        if (!GetModuleFileNameA(mods[i], path, MAX_PATH)) continue;
        const char *base = strrchr(path, '\\');
        base = base ? base + 1 : path;
        size_t k = 0;
        for (; base[k] && k < MAX_PATH - 1; ++k) low[k] = (char)tolower((unsigned char)base[k]);
        low[k] = 0;
        // check1: Ubisoft Connect's overlay lives in the launcher's folder (the game's own uplay loader in bin isn't one)
        char lowPath[MAX_PATH];
        size_t j = 0;
        for (; path[j] && j < MAX_PATH - 1; ++j) lowPath[j] = (char)tolower((unsigned char)path[j]);
        lowPath[j] = 0;
        const char *what = nullptr;
        if (strstr(lowPath, "\\ubisoft game launcher\\") && strstr(low, "overlay")) what = "Ubisoft Connect overlay";
        for (auto &e : kKnown)
            if (!what && strstr(low, e[0])) what = e[1];
        if (!what) continue;
        Log("overlay: %s is loaded (%s)", base, what);
        ++named;
        if (!strstr(list, what) && strlen(list) + strlen(what) + 3 < sizeof list) {
            if (list[0]) strcat(list, ", ");
            strcat(list, what);
        }
    }
    GuardNote("Overlays", list);
    if (named) Log("overlay: %d overlay or capture tool(s) loaded; if the game crashes or stutters, try turning them off for this game", named);
}
