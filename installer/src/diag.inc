// assist1: diagnostics that Check my PC and the reports share. Included by setup.cpp before check.inc.
//
// 1. Windows' own crash records. When the game crashes, Windows writes an "Application Error" event (ID 1000) with
//    the module the crash happened in and the exception code. That catches crashes before the mod's log starts, or
//    when the mod never loaded. Read through wevtapi.dll at run time (nothing to link; it's in every Windows 7+).
// 2. Known crash patterns: a small table, most specific first. Add a row when a new crash is understood.
// 3. Privacy: the reports replace the Windows user name, user folder and PC name with <user>, <userfolder>, <pc>.

#include <cctype>

// ---- privacy

static void replaceAllI(std::string& s, const std::string& what, const std::string& with) {
    if (what.empty()) return;
    std::string ls = s, lw = what;
    for (auto& c : ls) c = (char)tolower((unsigned char)c);
    for (auto& c : lw) c = (char)tolower((unsigned char)c);
    std::string out;
    size_t p = 0;
    for (;;) {
        size_t f = ls.find(lw, p);
        if (f == std::string::npos) break;
        out.append(s, p, f - p);
        out += with;
        p = f + what.size();
    }
    out.append(s, p, std::string::npos);
    s = out;
}
static bool isNameChar(char c) { return isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.' || (unsigned char)c >= 0x80; }
// The name on its own (not inside a longer word), e.g. in "Users\Richard\" or "user Richard".
static void replaceWordI(std::string& s, const std::string& what, const std::string& with) {
    if (what.size() < 3) return;  // "a" or "jo" would eat ordinary words; paths are covered by the user folder rule
    std::string ls = s, lw = what;
    for (auto& c : ls) c = (char)tolower((unsigned char)c);
    for (auto& c : lw) c = (char)tolower((unsigned char)c);
    std::string out;
    size_t p = 0, from = 0;
    for (;;) {
        size_t f = ls.find(lw, from);
        if (f == std::string::npos) break;
        bool startOk = f == 0 || !isNameChar(ls[f - 1]);
        bool endOk = f + lw.size() >= ls.size() || !isNameChar(ls[f + lw.size()]);
        if (startOk && endOk) {
            out.append(s, p, f - p);
            out += with;
            p = f + what.size();
        }
        from = f + 1;
    }
    out.append(s, p, std::string::npos);
    s = out;
}
static std::string redact(std::string r) {
    wchar_t buf[MAX_PATH + 1];
    DWORD n = MAX_PATH;
    std::string profile, user, pc;
    if (GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH)) profile = narrow(buf);
    if (GetUserNameW(buf, &n)) user = narrow(buf);
    n = MAX_PATH;
    if (GetComputerNameW(buf, &n)) pc = narrow(buf);
    if (!profile.empty()) {
        replaceAllI(r, profile, "<userfolder>");
        std::string fwd = profile;
        for (auto& c : fwd) if (c == '\\') c = '/';
        replaceAllI(r, fwd, "<userfolder>");
        // the folder's own name (it can differ from the account name), e.g. "C:\Users\Rich" in an old path
        size_t s = profile.find_last_of('\\');
        if (s != std::string::npos) replaceAllI(r, "\\Users\\" + profile.substr(s + 1) + "\\", "\\Users\\<user>\\");
    }
    if (!user.empty()) {
        replaceAllI(r, "\\Users\\" + user + "\\", "\\Users\\<user>\\");
        replaceWordI(r, user, "<user>");
    }
    if (!pc.empty()) replaceWordI(r, pc, "<pc>");
    return r;
}

// ---- Windows crash records

struct CrashRecord {
    wstring when;          // "2026-12-03 21:14" (UTC, as Windows stores it)
    wstring app, appPath;  // fc3_blooddragon_d3d11.exe and, on Windows 10+, its full path
    wstring module, moduleVersion, modulePath;
    wstring code;          // exception code, lower case, no 0x: c0000005
    wstring offset;        // lower case, no 0x, no leading zeros: 112d4
};

namespace evt {
typedef HANDLE(WINAPI* QueryFn)(HANDLE, LPCWSTR, LPCWSTR, DWORD);
typedef BOOL(WINAPI* NextFn)(HANDLE, DWORD, HANDLE*, DWORD, DWORD, PDWORD);
typedef BOOL(WINAPI* RenderFn)(HANDLE, HANDLE, DWORD, DWORD, PVOID, PDWORD, PDWORD);
typedef BOOL(WINAPI* CloseFn)(HANDLE);
const DWORD kChannelPath = 0x1, kReverse = 0x200, kRenderXml = 1;
}

static wstring hexClean(wstring s) {
    s = lower(s);
    if (s.compare(0, 2, L"0x") == 0) s = s.substr(2);
    size_t nz = s.find_first_not_of(L'0');
    return nz == wstring::npos ? L"0" : s.substr(nz);
}
// The <Data> values of an event's XML, in order (named or not: Windows 7 and 10 write them in the same order).
static vector<wstring> eventData(const wstring& xml) {
    vector<wstring> out;
    size_t p = xml.find(L"<EventData");
    while (p != wstring::npos) {
        p = xml.find(L"<Data", p);
        if (p == wstring::npos) break;
        size_t gt = xml.find(L'>', p);
        if (gt == wstring::npos) break;
        if (xml[gt - 1] == L'/') { out.push_back(L""); p = gt; continue; }  // <Data/>
        size_t end = xml.find(L"</Data>", gt);
        if (end == wstring::npos) break;
        wstring v = xml.substr(gt + 1, end - gt - 1);
        // the few XML escapes a path or version can hold
        for (auto e : {std::pair<const wchar_t*, const wchar_t*>{L"&amp;", L"&"}, {L"&lt;", L"<"}, {L"&gt;", L">"}, {L"&apos;", L"'"}, {L"&quot;", L"\""}}) {
            size_t q;
            while ((q = v.find(e.first)) != wstring::npos) v.replace(q, wcslen(e.first), e.second);
        }
        out.push_back(v);
        p = end;
    }
    return out;
}
static wstring eventTime(const wstring& xml) {
    size_t p = xml.find(L"SystemTime=");
    if (p == wstring::npos || p + 28 > xml.size()) return L"";
    wstring t = xml.substr(p + 12, 16);  // 2026-12-03T21:14
    if (t.size() > 10) t[10] = L' ';
    return t;
}

// The game's crashes in the last `days` days, newest first (at most `max`). Empty when Windows has none or the
// log can't be read. Only crashes of this game copy when Windows recorded the exe's path (Windows 10+).
static vector<CrashRecord> crashRecords(const wstring& g, int days = 30, size_t max = 5) {
    vector<CrashRecord> out;
    HMODULE m = LoadLibraryW(L"wevtapi.dll");
    if (!m) return out;
    auto query = (evt::QueryFn)GetProcAddress(m, "EvtQuery");
    auto next = (evt::NextFn)GetProcAddress(m, "EvtNext");
    auto render = (evt::RenderFn)GetProcAddress(m, "EvtRender");
    auto close = (evt::CloseFn)GetProcAddress(m, "EvtClose");
    if (!query || !next || !render || !close) { FreeLibrary(m); return out; }
    wstring xpath = L"*[System[Provider[@Name='Application Error'] and (EventID=1000) and TimeCreated[timediff(@SystemTime) <= " +
                    std::to_wstring((unsigned long long)days * 86400000ULL) + L"]]]";
    HANDLE q = query(nullptr, L"Application", xpath.c_str(), evt::kChannelPath | evt::kReverse);
    if (q) {
        wstring exe = lower(kExeName), want = g.empty() ? L"" : lower(fullPath(gameExe(g)));
        HANDLE ev[16];
        DWORD got = 0;
        int scanned = 0;
        while (out.size() < max && scanned < 400 && next(q, 16, ev, 2000, 0, &got) && got) {
            for (DWORD i = 0; i < got; i++, scanned++) {
                DWORD used = 0, props = 0;
                render(nullptr, ev[i], evt::kRenderXml, 0, nullptr, &used, &props);
                if (used && used < (1u << 20)) {
                    wstring xml(used / sizeof(wchar_t) + 1, L'\0');
                    if (render(nullptr, ev[i], evt::kRenderXml, (DWORD)(xml.size() * sizeof(wchar_t)), &xml[0], &used, &props)) {
                        vector<wstring> d = eventData(xml);
                        // AppName, AppVersion, AppTimeStamp, ModuleName, ModuleVersion, ModuleTimeStamp, ExceptionCode,
                        // FaultingOffset, ProcessId, ProcessCreationTime, AppPath, ModulePath, ...
                        if (d.size() >= 8 && lower(d[0]) == exe) {
                            CrashRecord c;
                            c.when = eventTime(xml);
                            c.app = d[0];
                            c.appPath = d.size() > 10 ? d[10] : L"";
                            c.module = d[3];
                            c.moduleVersion = d[4];
                            c.modulePath = d.size() > 11 ? d[11] : L"";
                            c.code = hexClean(d[6]);
                            c.offset = hexClean(d[7]);
                            if (want.empty() || c.appPath.empty() || lower(c.appPath) == want)
                                if (out.size() < max) out.push_back(c);
                        }
                    }
                }
                close(ev[i]);
            }
        }
        close(q);
    }
    FreeLibrary(m);
    return out;
}

static wstring crashLine(const CrashRecord& c) {
    return c.when + L" UTC  " + (c.module.empty() ? L"unknown module" : c.module) + (c.moduleVersion.empty() ? L"" : L" " + c.moduleVersion) +
           L"  code " + c.code + L"  at +" + c.offset;
}

// ---- known crash patterns

struct CrashPattern {
    const wchar_t* module;  // lower-case part of the module name ("" = any)
    const wchar_t* code;    // exception code ("" = any)
    const wchar_t* offset;  // offset ("" = any)
    const wchar_t* title;   // what it is, short
    const wchar_t* advice;  // what to do
};
// Most specific first. The mod's own DLL and the game's own files are handled in matchCrash.
static const CrashPattern kCrashPatterns[] = {
    {L"systemdetection.dll", L"c0000005", L"112d4", L"the game's own bug on CPUs with 32 or more threads",
     L"The mod works round it since v0.70, so the mod did not load that time. Run Install, and check Windows Security > Protection history in case antivirus took the mod's file."},
    {L"", L"c000001d", L"", L"an instruction your CPU doesn't have",
     L"Code in that module needs a newer CPU feature (often AVX). Use Get help > Problem report for GitHub: the mod's author needs to know which module."},
    {L"nvwgf2um", L"", L"", L"the NVIDIA graphics driver",
     L"Set NVIDIA Threaded optimization Off for this game (Check my PC can do it), close overlays, and update the NVIDIA driver."},
    {L"nvd3dum", L"", L"", L"the NVIDIA graphics driver",
     L"Set NVIDIA Threaded optimization Off for this game (Check my PC can do it), close overlays, and update the NVIDIA driver."},
    {L"atidxx32", L"", L"", L"the AMD graphics driver", L"Update the AMD driver and close overlays (AMD's own overlay too)."},
    {L"amdxx32", L"", L"", L"the AMD graphics driver", L"Update the AMD driver and close overlays (AMD's own overlay too)."},
    {L"atiumdag", L"", L"", L"the AMD graphics driver", L"Update the AMD driver and close overlays (AMD's own overlay too)."},
    {L"igd10iumd32", L"", L"", L"the Intel graphics driver", L"Update the Intel graphics driver. If the PC also has an NVIDIA or AMD card, make Windows use that one for the game."},
    {L"rtsshooks", L"", L"", L"RivaTuner (MSI Afterburner's on-screen display)", L"Close RivaTuner and MSI Afterburner, or set the game's Application detection level to None in RivaTuner."},
    {L"gameoverlayrenderer", L"", L"", L"the Steam overlay", L"Turn the Steam overlay off for this game: Steam > Library > right-click the game > Properties > General."},
    {L"discordhook", L"", L"", L"Discord's overlay", L"Discord > Settings > Game Overlay: turn it off."},
    {L"graphics-hook32", L"", L"", L"OBS game capture", L"In OBS use Window or Display capture instead of Game capture."},
    {L"nvspcap", L"", L"", L"the NVIDIA overlay / recorder", L"Turn the NVIDIA overlay off: Alt+Z > Settings, or the NVIDIA app's overlay switch."},
    {L"reshade", L"", L"", L"ReShade", L"Remove ReShade from the game's bin folder: it hooks the same graphics as the mod."},
    {L"uplay_overlay", L"", L"", L"the Ubisoft Connect overlay", L"Ubisoft Connect > Settings > General: untick the in-game overlay."},
    {L"virtualdesktop", L"", L"", L"Virtual Desktop's OpenXR runtime (VDXR)", L"Restart Virtual Desktop on the PC and in the headset, and update it. If it keeps happening, try SteamVR as the OpenXR runtime."},
    {L"vrclient", L"", L"", L"SteamVR", L"Restart SteamVR and update it (2.17 or newer). Or try another OpenXR runtime."},
    {L"libovrrt32", L"", L"", L"the Meta / Oculus runtime", L"Restart the Meta Quest Link app, or use Virtual Desktop (VDXR) or SteamVR as the OpenXR runtime."},
    {L"openxr", L"", L"", L"the OpenXR runtime or loader", L"Restart your VR app (Virtual Desktop, SteamVR...) and update it, then run Install again so the mod's OpenXR loader is fresh."},
    {L"xaudio2_7", L"", L"", L"Windows' sound library (XAudio2)", L"Often a sound device appearing or disappearing as the game starts (a headset's audio). Pick your sound output before starting the game."},
    {L"", L"c00000fd", L"", L"a stack overflow", L"Not a known pattern. Use Get help on Setup's main menu: Ask an AI, or a problem report for GitHub."},
};

// What a crash most likely was. *mine = it happened inside this mod's DLL.
static const wchar_t* matchCrash(const CrashRecord& c, const wstring& g, wstring* advice, bool* mine) {
    wstring m = lower(c.module);
    *mine = false;
    bool loaderName = m == L"dinput8.dll" || m == L"version.dll";
    bool inBin = !c.modulePath.empty() && !g.empty() && lower(parentDir(c.modulePath)) == lower(fullPath(binDir(g)));
    bool winVersion = c.moduleVersion.compare(0, 3, L"10.") == 0 || c.moduleVersion.compare(0, 2, L"6.") == 0;  // Windows' own copy
    for (auto& p : kCrashPatterns) {  // CPU first: the c000001d row has no module
        if (*p.module && m.find(p.module) == wstring::npos) continue;
        if (*p.code && c.code != p.code) continue;
        if (*p.offset && c.offset != p.offset) continue;
        if (!*p.module && !*p.code) continue;
        if (!*p.module && wcscmp(p.code, L"c000001d") != 0 && loaderName && (inBin || !winVersion)) break;  // ours: below
        *advice = p.advice;
        return p.title;
    }
    if (loaderName && (inBin || (!c.moduleVersion.empty() && !winVersion))) {
        *mine = true;
        *advice = L"A bug in the mod (or something it didn't expect on this PC). Use Get help > Problem report for GitHub and post it; the crash record is in it.";
        return L"the VR mod itself";
    }
    if (m == lower(kExeName) || m == L"fc3_d3d11.dll" || m == L"fc3.dll") {
        *advice = L"Test without VR: in bin\\fc3vr.ini under [bd] set Engine=0. Still crashing? Verify the game files in Steam or Ubisoft Connect, "
                  L"run Install again, and close overlays. Crashing only with Engine=1? Use Get help on Setup's main menu.";
        return L"the game's own code";
    }
    *advice = L"Not a known pattern. Use Get help on Setup's main menu: Ask an AI, or a problem report for GitHub.";
    return nullptr;
}

// For the reports: the records and what each most likely was.
static std::string crashText(const vector<CrashRecord>& crashes, const wstring& g) {
    if (crashes.empty()) return "None in the last 30 days (or Windows' log couldn't be read).\r\n";
    std::string r;
    for (auto& c : crashes) {
        wstring advice;
        bool mine;
        const wchar_t* what = matchCrash(c, g, &advice, &mine);
        r += narrow(crashLine(c)) + "\r\n";
        if (!c.modulePath.empty()) r += "       module file: " + narrow(c.modulePath) + "\r\n";
        r += "       most likely: " + (what ? narrow(what) : std::string("unknown")) + "\r\n";
    }
    return r;
}
