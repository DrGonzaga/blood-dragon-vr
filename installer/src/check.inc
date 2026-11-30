// check1 (Setup bd176): "Check my PC". Looks at every step of a working setup that Setup can see, says what is still
// to do, and fixes what it safely can. Included by setup.cpp after the other flows (it uses their helpers).
//
// What it can see: the mod's files, the 4 GB patch, the Steam lock, the shortcut, the game version, the game's
// settings file, the OpenXR runtime, NVIDIA's Threaded optimization (through NVIDIA's own driver settings API),
// overlay and capture programs running now, Ubisoft Connect's overlay and offline settings, compatibility settings on
// the exe, and what happened in the last game run (the mod writes it to bin\fc3vr-state.ini: stage reached, whether VR
// started, why not, which overlays were loaded into the game).

enum CheckState { kOk, kFix, kWarn, kInfo, kUnknown };
struct CheckItem {
    CheckState st;
    wstring title, advice;
    int fix = 0;  // 1 = NVIDIA threaded optimization, 2 = game settings file, 3 = run Install, 4 = bin writable, 5 = Controlled folder access
};

// ---- NVIDIA driver settings (NVAPI DRS), loaded at run time: no NVIDIA SDK needed, nothing happens on AMD/Intel ----
namespace nv {
typedef void*(__cdecl* QueryFn)(unsigned);
typedef int(__cdecl* InitFn)();
typedef int(__cdecl* SessionFn)(void**);
typedef int(__cdecl* SessionOnlyFn)(void*);
typedef int(__cdecl* FindAppFn)(void*, const wchar_t*, void**, void*);
typedef int(__cdecl* GetSettingFn)(void*, void*, unsigned, void*);
typedef int(__cdecl* SetSettingFn)(void*, void*, void*);
typedef int(__cdecl* BaseProfileFn)(void*, void**);
typedef int(__cdecl* CreateProfileFn)(void*, void*, void**);
typedef int(__cdecl* CreateAppFn)(void*, void*, void*);
typedef int(__cdecl* FindProfileFn)(void*, const wchar_t*, void**);

const unsigned kThreadedOptimization = 0x20C1221E;  // OGL_THREAD_CONTROL_ID: "Threaded optimization" (D3D too)
const unsigned kOn = 1, kOff = 2;                   // 0 = Auto (the default, which is on for most games)
const int kSettingNotFound = -160;  // (also: -163 profile not found, -166 exe not found)

#pragma pack(push, 4)
struct Setting {  // NVDRS_SETTING_V1
    unsigned version;
    wchar_t name[2048];
    unsigned id, type, location, isCurrentPredefined, isPredefinedValid;
    union { unsigned u32; unsigned char bin[4100]; } predefined;
    union { unsigned u32; unsigned char bin[4100]; } current;
};
struct App {  // NVDRS_APPLICATION_V1
    unsigned version, isPredefined;
    wchar_t appName[2048], friendlyName[2048], launcher[2048];
};
struct Profile {  // NVDRS_PROFILE_V1
    unsigned version;
    wchar_t name[2048];
    unsigned gpuSupport, isPredefined, numOfApps, numOfSettings;
};
#pragma pack(pop)
static_assert(sizeof(Setting) == 0x3020, "NVDRS_SETTING_V1 size");
static_assert(sizeof(App) == 12296, "NVDRS_APPLICATION_V1 size");
static_assert(sizeof(Profile) == 4116, "NVDRS_PROFILE_V1 size");
template <class T> unsigned ver() { return (unsigned)sizeof(T) | (1u << 16); }

struct Api {
    bool ok = false;
    SessionFn create = nullptr;
    SessionOnlyFn destroy = nullptr, load = nullptr, save = nullptr;
    FindAppFn findApp = nullptr;
    GetSettingFn get = nullptr;
    SetSettingFn set = nullptr;
    BaseProfileFn base = nullptr;
    CreateProfileFn createProfile = nullptr;
    CreateAppFn createApp = nullptr;
    FindProfileFn findProfile = nullptr;
};
static Api& api() {
    static Api a;
    static bool tried = false;
    if (tried) return a;
    tried = true;
    HMODULE m = LoadLibraryW(L"nvapi.dll");  // Setup is 32-bit: SysWOW64\nvapi.dll, there with any NVIDIA driver
    if (!m) return a;
    auto q = (QueryFn)GetProcAddress(m, "nvapi_QueryInterface");
    if (!q) return a;
    auto init = (InitFn)q(0x0150E828);
    a.create = (SessionFn)q(0x0694D52E);
    a.destroy = (SessionOnlyFn)q(0xDAD9CFF8);
    a.load = (SessionOnlyFn)q(0x375DBD6B);
    a.save = (SessionOnlyFn)q(0xFCBC7E14);
    a.findApp = (FindAppFn)q(0xEEE566B2);
    a.get = (GetSettingFn)q(0x73BF8338);
    a.set = (SetSettingFn)q(0x577DD202);
    a.base = (BaseProfileFn)q(0xDA8466A0);
    a.createProfile = (CreateProfileFn)q(0xCC176068);
    a.createApp = (CreateAppFn)q(0x4347A9DE);
    a.findProfile = (FindProfileFn)q(0x7E4A9A0B);
    a.ok = init && a.create && a.destroy && a.load && a.save && a.findApp && a.get && a.set && a.base && a.createProfile &&
           a.createApp && a.findProfile && init() == 0;
    return a;
}
// The value the game gets: its own profile's, else the global one. -1 = couldn't read. *where = which profile.
static int threadedOptimization(wstring* where) {
    Api& a = api();
    if (!a.ok) return -1;
    void* s = nullptr;
    if (a.create(&s) != 0) return -1;
    int out = -1;
    if (a.load(s) == 0) {
        void* prof = nullptr;
        App app = {};
        app.version = ver<App>();
        static wchar_t exe[2048];
        wcscpy(exe, kExeName);
        int r = a.findApp(s, exe, &prof, &app);
        Setting st = {};
        st.version = ver<Setting>();
        if (r == 0 && a.get(s, prof, kThreadedOptimization, &st) == 0) {
            out = st.current.u32;
            if (where) *where = L"game's own NVIDIA profile";
        } else {  // not in a profile of its own (or the setting isn't in it): the global value applies
            void* base = nullptr;
            st = {};
            st.version = ver<Setting>();
            if (a.base(s, &base) == 0) {
                int g = a.get(s, base, kThreadedOptimization, &st);
                if (g == 0) out = st.current.u32;
                else if (g == kSettingNotFound) out = 0;  // never set anywhere: Auto
                if (where) *where = L"NVIDIA global settings";
            }
        }
    }
    a.destroy(s);
    return out;
}
// Threaded optimization Off for the game's exe only: in its NVIDIA profile, or a new "Blood Dragon VR" profile.
static wstring setThreadedOptimizationOff() {
    Api& a = api();
    if (!a.ok) return L"NVIDIA's settings can't be reached on this PC.";
    void* s = nullptr;
    if (a.create(&s) != 0) return L"NVIDIA's settings couldn't be opened.";
    wstring err;
    if (a.load(s) != 0) err = L"NVIDIA's settings couldn't be loaded.";
    void* prof = nullptr;
    if (err.empty()) {
        App app = {};
        app.version = ver<App>();
        static wchar_t exe[2048], pname[2048];
        wcscpy(exe, kExeName);
        wcscpy(pname, L"Blood Dragon VR");
        int r = a.findApp(s, exe, &prof, &app);
        if (r != 0) {  // kExeNotFound: the game has no NVIDIA profile, so make ours
            r = a.findProfile(s, pname, &prof);
            if (r != 0) {  // kProfileNotFound
                Profile p = {};
                p.version = ver<Profile>();
                wcscpy(p.name, L"Blood Dragon VR");
                r = a.createProfile(s, &p, &prof);
            }
            if (r == 0) {
                App n = {};
                n.version = ver<App>();
                wcscpy(n.appName, kExeName);
                wcscpy(n.friendlyName, L"Far Cry 3 Blood Dragon (VR)");
                r = a.createApp(s, prof, &n);
            }
        }
        if (r != 0) err = L"NVIDIA wouldn't add the game to its settings (error " + std::to_wstring(r) + L").";
    }
    if (err.empty()) {
        Setting st = {};
        st.version = ver<Setting>();
        st.id = kThreadedOptimization;
        st.type = 0;  // NVDRS_DWORD_TYPE
        st.current.u32 = kOff;
        int r = a.set(s, prof, &st);
        if (r == 0) r = a.save(s);
        if (r != 0) err = L"NVIDIA wouldn't save the setting (error " + std::to_wstring(r) + L").";
    }
    a.destroy(s);
    return err;
}
}  // namespace nv

static bool processRunning(const wchar_t* exe) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    bool hit = false;
    for (BOOL ok = Process32FirstW(s, &pe); ok; ok = Process32NextW(s, &pe))
        if (lower(pe.szExeFile) == lower(exe)) { hit = true; break; }
    CloseHandle(s);
    return hit;
}

// check2: run a command hidden and keep what it prints (PowerShell for Windows Security's own answers). "" on failure.
static std::string runCapture(wstring cmd, DWORD timeoutMs) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return {};
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si = {sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi;
    std::string out;
    if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(wr);
        wr = nullptr;
        DWORD start = GetTickCount();
        for (;;) {
            DWORD avail = 0;
            if (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail) {
                char b[4096];
                DWORD got = 0;
                if (ReadFile(rd, b, sizeof b, &got, nullptr) && got) out.append(b, got);
                continue;
            }
            if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
                DWORD got = 0;
                char b[4096];
                while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail && ReadFile(rd, b, sizeof b, &got, nullptr) && got) out.append(b, got);
                break;
            }
            if (GetTickCount() - start > timeoutMs) { TerminateProcess(pi.hProcess, 1); out.clear(); break; }
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    if (wr) CloseHandle(wr);
    CloseHandle(rd);
    return out;
}
// 64-bit PowerShell from 32-bit Setup (Sysnative), so Windows Security's cmdlets answer.
static std::string powershell(const wstring& script, DWORD timeoutMs = 20000) {
    wchar_t win[MAX_PATH];
    GetWindowsDirectoryW(win, MAX_PATH);
    wstring ps = wstring(win) + L"\\Sysnative\\WindowsPowerShell\\v1.0\\powershell.exe";
    if (!fileExists(ps)) ps = wstring(win) + L"\\System32\\WindowsPowerShell\\v1.0\\powershell.exe";
    return runCapture(L"\"" + ps + L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"" + script + L"\"", timeoutMs);
}
static vector<std::string> outLines(const std::string& s) {
    vector<std::string> v;
    size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find('\n', p);
        if (e == std::string::npos) e = s.size();
        std::string l = s.substr(p, e - p);
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (!l.empty()) v.push_back(l);
        p = e + 1;
    }
    return v;
}
static wstring widen(const std::string& s) { return utf8(s); }
static bool startsWithI(const wstring& a, const wstring& b) { return !b.empty() && lower(a).compare(0, b.size(), lower(b)) == 0; }
// Windows Security's "Controlled folder access" (ransomware protection): 1 = on, 2 = audit only, 0 = off.
static DWORD controlledFolderAccess() {
    DWORD v = 0, n = sizeof v;
    const wchar_t* k = L"SOFTWARE\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access";
    const wchar_t* pk = L"SOFTWARE\\Policies\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access";
    if (RegGetValueW(HKEY_LOCAL_MACHINE, pk, L"EnableControlledFolderAccess", RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6464KEY, nullptr, &v, &n) == ERROR_SUCCESS) return v;
    n = sizeof v;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, k, L"EnableControlledFolderAccess", RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6464KEY, nullptr, &v, &n) == ERROR_SUCCESS) return v;
    return 0;
}
static bool cfaAllows(const wstring& exe) {
    HKEY h;
    const wchar_t* k = L"SOFTWARE\\Microsoft\\Windows Defender\\Windows Defender Exploit Guard\\Controlled Folder Access\\AllowedApplications";
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, k, 0, KEY_READ | KEY_WOW64_64KEY, &h) != ERROR_SUCCESS) return false;
    bool hit = false;
    for (DWORD i = 0; i < 512 && !hit; ++i) {
        wchar_t n[MAX_PATH * 2];
        DWORD nl = MAX_PATH * 2;
        if (RegEnumValueW(h, i, n, &nl, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        hit = lower(n) == lower(exe);
    }
    RegCloseKey(h);
    return hit;
}
// Steam's per-game "Enable the Steam Overlay while in-game" (localconfig.vdf, apps > 233270 > OverlayAppEnable).
// 0 = off, 1 = on, -1 = not set for this game (Steam's general setting applies), -2 = no Steam config found.
static int steamOverlayForGame() {
    wstring steam = slashes(regString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", 0));
    if (steam.empty()) return -2;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((steam + L"\\userdata\\*").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return -2;
    wstring best;
    FILETIME bt = {};
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        wstring p = steam + L"\\userdata\\" + fd.cFileName + L"\\config\\localconfig.vdf";
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a) && (best.empty() || CompareFileTime(&a.ftLastWriteTime, &bt) > 0)) best = p, bt = a.ftLastWriteTime;
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    std::string v;
    if (best.empty() || !readFile(best, v)) return -2;
    // the game's block: "233270" { ... } inside "apps"
    size_t apps = v.find("\"apps\"");
    while (apps != std::string::npos) {
        size_t a = v.find("\"233270\"", apps);
        if (a == std::string::npos) break;
        size_t open = v.find('{', a);
        if (open == std::string::npos) break;
        int depth = 0;
        size_t i = open;
        for (; i < v.size(); ++i) { if (v[i] == '{') ++depth; else if (v[i] == '}' && --depth == 0) break; }
        std::string blk = v.substr(open, i - open);
        size_t o = blk.find("\"OverlayAppEnable\"");
        if (o != std::string::npos) {
            size_t q = blk.find('"', o + 18);
            if (q != std::string::npos && q + 1 < blk.size()) return blk[q + 1] == '0' ? 0 : 1;
        }
        apps = v.find("\"apps\"", apps + 6);
        if (apps != std::string::npos && apps < a) break;
    }
    return -1;
}


// check2: could the player's normal (not admin) Windows account write here? Setup itself runs as admin, so this asks
// Windows with the account's limited UAC token (or the admin token with the Administrators group taken out).
static bool normalUserCanWrite(const wstring& path, bool dir) {
    HANDLE tok = nullptr, limited = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &tok)) return true;
    TOKEN_LINKED_TOKEN lt = {};
    DWORD n = 0;
    TOKEN_ELEVATION_TYPE et = TokenElevationTypeDefault;
    GetTokenInformation(tok, TokenElevationType, &et, sizeof et, &n);
    if (et == TokenElevationTypeFull && GetTokenInformation(tok, TokenLinkedToken, &lt, sizeof lt, &n)) limited = lt.LinkedToken;
    if (!limited) {
        BYTE sid[SECURITY_MAX_SID_SIZE];
        DWORD sl = sizeof sid;
        HANDLE r = nullptr;
        if (CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, sid, &sl)) {
            SID_AND_ATTRIBUTES dis = {sid, 0};
            if (CreateRestrictedToken(tok, DISABLE_MAX_PRIVILEGE, 1, &dis, 0, nullptr, 0, nullptr, &r)) {
                DuplicateToken(r, SecurityIdentification, &limited);
                CloseHandle(r);
            }
        }
    }
    CloseHandle(tok);
    if (!limited) return true;
    DWORD need = 0;
    const SECURITY_INFORMATION si = OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION;
    GetFileSecurityW(path.c_str(), si, nullptr, 0, &need);
    vector<BYTE> sd(need ? need : 1);
    bool ok = true;
    if (need && GetFileSecurityW(path.c_str(), si, sd.data(), need, &need)) {
        GENERIC_MAPPING gm = {FILE_GENERIC_READ, FILE_GENERIC_WRITE, FILE_GENERIC_EXECUTE, FILE_ALL_ACCESS};
        DWORD want = dir ? FILE_ADD_FILE : FILE_WRITE_DATA, granted = 0;
        BOOL status = FALSE;
        PRIVILEGE_SET ps;
        DWORD psl = sizeof ps;
        MapGenericMask(&want, &gm);
        if (AccessCheck(sd.data(), limited, want, &gm, &ps, &psl, &granted, &status)) ok = status != FALSE;
    }
    CloseHandle(limited);
    return ok;
}

static bool gpuIsNvidia() {
    DISPLAY_DEVICEW dd = {sizeof dd};
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); ++i, dd.cb = sizeof dd)
        if (lower(dd.DeviceString).find(L"nvidia") != wstring::npos) return true;
    return false;
}
// An attribute's value in the game's settings file ("" when not there).
static std::string xmlAttr(const std::string& xml, const char* name) {
    std::string pat = std::string(" ") + name + "=\"";
    size_t p = xml.find(pat);
    if (p == std::string::npos) return {};
    p += pat.size();
    size_t e = xml.find('"', p);
    return e == std::string::npos ? std::string() : xml.substr(p, e - p);
}
static wstring stateValue(const wstring& file, const wchar_t* sec, const wchar_t* key) {
    wchar_t v[512] = L"";
    GetPrivateProfileStringW(sec, key, L"", v, 512, file.c_str());
    return v;
}
// Ubisoft Connect's settings.yml: a top-level "key: value" (section "") or an indented one under "section:" ("" = not found).
static std::string ymlValue(const std::string& yml, const char* section, const char* key) {
    std::string cur, k = std::string(key) + ":";
    size_t p = 0;
    while (p < yml.size()) {
        size_t e = yml.find('\n', p);
        if (e == std::string::npos) e = yml.size();
        std::string l = yml.substr(p, e - p);
        p = e + 1;
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.empty()) continue;
        bool top = l[0] != ' ' && l[0] != '\t';
        size_t i = l.find_first_not_of(" \t");
        if (i == std::string::npos) continue;
        std::string t = l.substr(i);
        if (top && t.size() > 1 && t.back() == ':') { cur = t.substr(0, t.size() - 1); continue; }
        if (top) cur.clear();
        if (cur != section || t.compare(0, k.size(), k) != 0) continue;
        std::string v = t.substr(k.size());
        v.erase(0, v.find_first_not_of(' '));
        return v;
    }
    return {};
}

static vector<CheckItem> checkPc(const wstring& g) {
    vector<CheckItem> out;
    auto add = [&](CheckState st, const wstring& t, const wstring& a = L"", int fix = 0) { out.push_back({st, t, a, fix}); };

    // ---- the game and the mod's files
    if (g.empty() || !isGameDir(g)) {
        add(kFix, L"Game folder", L"Setup didn't find Far Cry 3 Blood Dragon. Choose 1 Install and pick its folder.");
        return out;
    }
    if (!knownGameVersion(g)) add(kWarn, L"Game version: unknown", L"Verify the game files in Steam or Ubisoft Connect, then run Install again.");
    else add(kOk, isUbiCopy(g) ? L"Game version: Ubisoft Connect" : L"Game version: Steam");

    const wstring bin = binDir(g);
    vector<wstring> ours;
    for (auto n : kLoaders) if (fileExists(bin + L"\\" + n) && isOurDll(bin + L"\\" + n)) ours.push_back(n);
    if (ours.empty())
        add(kFix, L"VR mod file: missing", L"Not in bin. If you installed it, antivirus probably took it: Windows Security > "
                                           L"Protection history > Allow / Restore. Then run Install.", 3);
    else if (ours.size() > 1)
        add(kWarn, L"VR mod file: two copies (version.dll and dinput8.dll)", L"Only one runs. Run Install to tidy up.", 3);
    else {
        wstring b = modBuildOf(bin + L"\\" + ours[0]);
        add(kOk, L"VR mod file: " + ours[0] + (b.empty() ? L"" : L" (build " + b + L")"));
    }
    {
        vector<wstring> f = foreignDlls(g);
        if (!f.empty()) {
            wstring names;
            for (auto& n : f) names += (names.empty() ? L"" : L", ") + n;
            add(kWarn, L"Other mods' files in bin: " + names, L"They hook the game too. If it crashes or stays flat, move them out of bin to test.");
        }
    }
    {
        wstring err;
        int laa = largeAddress(gameExe(g), 0, &err);
        if (laa == 1) add(kOk, L"4 GB memory patch: on");
        else add(kFix, L"4 GB memory patch: off", L"VR needs more than 2 GB. Run Install (it's ticked by default).", 3);
    }
    if (!steamManifest(g).empty()) {
        if (isReadOnly(steamManifest(g))) add(kOk, L"Steam updates: locked");
        else add(kWarn, L"Steam updates: not locked", L"A Steam update can undo the mod. Run Install with \"Stop Steam updating the game\" ticked.", 3);
    }
    {
        wstring lnk = desktopShortcut(g);
        if (!lnk.empty() && fileExists(lnk) && shortcutIsFor(lnk, g)) {
            std::string d;
            readFile(lnk, d);
            bool off = d.find("-offline") != std::string::npos || d.find(std::string("-\0o\0f\0f\0l\0i\0n\0e", 15)) != std::string::npos;
            add(kOk, wstring(L"Desktop shortcut: there") + (off ? L" (starts offline)" : L""));
        } else {
            add(kWarn, L"Desktop shortcut: missing", L"Start the game from Setup's shortcut: it skips the launchers. Run Install with the shortcut ticked.", 3);
        }
    }
    // ---- the game's settings file
    {
        vector<wstring> dirs = profileDirs();
        wstring found;
        FILETIME best = {};
        for (auto& d : dirs) {
            WIN32_FILE_ATTRIBUTE_DATA a;
            wstring p = d + L"\\GamerProfile.xml";
            if (GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a) && (found.empty() || CompareFileTime(&a.ftLastWriteTime, &best) > 0))
                found = p, best = a.ftLastWriteTime;
        }
        std::string x;
        if (found.empty()) add(kFix, L"Game settings file: none yet", L"The game's first run would be full screen. Setup can write a windowed one.", 2);
        else if (!readFile(found, x)) add(kUnknown, L"Game settings file: can't be read");
        else {
            bool full = xmlAttr(x, "Fullscreen") == "1", mt = xmlAttr(x, "D3D11MultithreadedRendering") == "1";
            if (full || mt) add(kInfo, wstring(L"Game settings: ") + (full ? L"full screen" : L"") + (full && mt ? L", " : L"") + (mt ? L"multithreaded rendering on" : L""),
                                L"The mod switches these off at every start. Nothing to do.");
            else add(kOk, L"Game settings file: windowed, multithreaded rendering off");
        }
    }
    // ---- headset
    {
        wstring xr = openXrRuntime();
        int bits = runtimeBits();
        wstring name = fileName(xr);
        if (bits == 0) add(kFix, L"OpenXR runtime: none set (32-bit)", L"Virtual Desktop: Settings > OpenXR Runtime > VDXR. Or SteamVR 2.17+: Settings > OpenXR > Set SteamVR as OpenXR runtime.");
        else if (bits == 64) add(kFix, L"OpenXR runtime: 64-bit only (" + name + L")", L"The game is 32-bit. Set Virtual Desktop (VDXR) or SteamVR 2.17+ as OpenXR runtime.");
        else if (bits < 0) add(kFix, L"OpenXR runtime: its file is missing (" + name + L")", L"Reinstall your VR app, or set another one as OpenXR runtime.");
        else add(kOk, L"OpenXR runtime: " + name + L" (32-bit)");
    }
    // ---- NVIDIA
    if (gpuIsNvidia()) {
        wstring where;
        int to = nv::threadedOptimization(&where);
        if (to == (int)nv::kOff) add(kOk, L"NVIDIA Threaded optimization: off");
        else if (to < 0) add(kUnknown, L"NVIDIA Threaded optimization: couldn't check", L"Set it Off by hand: NVIDIA Control Panel > Manage 3D settings > Program Settings > fc3_blooddragon_d3d11.exe.");
        else add(kFix, wstring(L"NVIDIA Threaded optimization: ") + (to == (int)nv::kOn ? L"on" : L"Auto") + L" (" + where + L")",
                 L"Off halves the stutters and stops driver crashes. Setup can set it Off for this game only.", 1);
    }
    // ---- overlays and capture tools running now
    {
        static const wchar_t* const kRun[][3] = {
            {L"RTSS.exe", L"RivaTuner Statistics Server is running", L"Its overlay often crashes Dunia games. Close it, or add the game in RivaTuner with Application detection level None."},
            {L"MSIAfterburner.exe", L"MSI Afterburner is running", L"Its on-screen display uses RivaTuner. Close it for this game, or turn the OSD off."},
            {L"obs64.exe", L"OBS is running", L"Game capture hooks the same graphics. Use window or display capture instead."},
            {L"obs32.exe", L"OBS is running", L"Game capture hooks the same graphics. Use window or display capture instead."},
            {L"Discord.exe", L"Discord is running", L"Turn its in-game overlay off: Discord > Settings > Game Overlay."},
            {L"NVIDIA Overlay.exe", L"NVIDIA overlay is running", L"Turn it off for this game: Alt+Z > Settings, or the NVIDIA app's overlay switch."},
            {L"Medal.exe", L"Medal is running", L"Close it for this game."},
            {L"bdcam.exe", L"Bandicam is running", L"Close it for this game."},
            {L"Action.exe", L"Mirillis Action is running", L"Close it for this game."}};
        for (auto& r : kRun)
            if (processRunning(r[0])) add(kWarn, r[1], r[2]);
    }
    // ---- Ubisoft Connect
    {
        wchar_t la[MAX_PATH];
        std::string yml;
        if (GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH) && readFile(wstring(la) + L"\\Ubisoft Game Launcher\\settings.yml", yml)) {
            std::string ov = ymlValue(yml, "overlay", "enabled"), off = ymlValue(yml, "", "offline");
            if (ov == "true") add(kWarn, L"Ubisoft Connect overlay: on", L"Ubisoft Connect > Settings > General: untick the in-game overlay.");
            else if (ov == "false") add(kOk, L"Ubisoft Connect overlay: off");
            if (off == "true") add(kOk, L"Ubisoft Connect: set to start offline");
            else add(kInfo, L"Ubisoft Connect: online", L"Fine. If its sign-in or pop-ups get in the way, see Setup tips: PLAYING OFFLINE.");
        }
    }
    // ---- where the game is (check2)
    {
        wchar_t pf[MAX_PATH] = L"", pf86[MAX_PATH] = L"";
        GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH);
        GetEnvironmentVariableW(L"ProgramFiles(x86)", pf86, MAX_PATH);
        wstring full = fullPath(g) + L"\\";
        bool underPf = (pf[0] && startsWithI(full, wstring(pf) + L"\\")) || (pf86[0] && startsWithI(full, wstring(pf86) + L"\\"));
        wchar_t la[MAX_PATH];
        bool movedLog = GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH) && fileExists(wstring(la) + L"\\BloodDragonVR\\fc3vr.log") &&
                        !fileExists(bin + L"\\fc3vr.log");
        // Can the player's normal (not admin) account write in bin, and to the mod's settings file?
        bool usersWrite = normalUserCanWrite(bin, true) && (!fileExists(bin + L"\\fc3vr.ini") || normalUserCanWrite(bin + L"\\fc3vr.ini", false));
        if ((underPf || movedLog) && !usersWrite)
            add(kFix, underPf ? L"Game folder is under Program Files" : L"The game couldn't write its bin folder last time",
                L"Windows stops the game saving the mod's settings and log there (VR menu changes are lost). Setup can let your "
                L"Windows user change files in the game's bin folder only.", 4);
        else if (underPf) add(kOk, L"Game folder: under Program Files, bin folder writable");
        else add(kOk, L"Game folder: " + shorten(g, 50));
        if (lower(g).find(L"\\onedrive") != wstring::npos)
            add(kWarn, L"Game folder is inside OneDrive", L"OneDrive syncing can lock or remove game files. Move the game (or its Steam library) out of OneDrive.");
        for (wchar_t ch : g)
            if (ch > 127) { add(kInfo, L"Game folder has non-English letters in its path", L"Untested. If the mod doesn't load, try a library folder with plain letters."); break; }
    }
    // ---- antivirus (check2)
    {
        std::string av = powershell(L"Get-CimInstance -Namespace root/SecurityCenter2 -ClassName AntiVirusProduct -ErrorAction SilentlyContinue | ForEach-Object { 'BDVR|' + $_.displayName }", 15000);
        vector<std::string> names;
        for (auto& l : outLines(av)) if (l.compare(0, 5, "BDVR|") == 0 && l.size() > 5) names.push_back(l.substr(5));
        wstring list;
        bool other = false;
        for (auto& n : names) {
            list += (list.empty() ? L"" : L", ") + widen(n);
            if (lower(widen(n)).find(L"defender") == wstring::npos) other = true;
        }
        if (!list.empty()) add(other ? kWarn : kInfo, L"Antivirus: " + list,
                                other ? L"If the mod goes missing or the game won't start, allow the game's bin folder in this antivirus (it flags "
                                        L"unsigned DLLs that load into games)."
                                      : L"Windows Security is fine with the mod as a rule. If it ever removes it, Setup says so below.");
        // What Windows Security removed from the game or Setup (its own history)
        std::string hist = powershell(L"Get-MpThreatDetection -ErrorAction SilentlyContinue | Where-Object { ($_.Resources -join ' ') -match 'Blood Dragon|BloodDragonVR|fc3vr' } | "
                                      L"ForEach-Object { 'BDVR|' + $_.InitialDetectionTime.ToString('d MMM yyyy') + ': ' + (($_.Resources | Select-Object -First 1) -replace '^file:_','') }", 20000);
        vector<std::string> hits;
        for (auto& l : outLines(hist)) if (l.compare(0, 5, "BDVR|") == 0) hits.push_back(l.substr(5));
        for (size_t i = 0; i < hits.size() && i < 4; ++i)
                add(kFix, L"Windows Security took a file: " + widen(hits[i]),
                    L"Windows Security > Virus & threat protection > Protection history: open it, Actions > Allow (or Restore). Then run Install.");
        DWORD cfa = controlledFolderAccess();
        if (cfa == 1 && !cfaAllows(gameExe(g)))
            add(kFix, L"Controlled folder access is on, the game isn't allowed",
                L"Windows Security blocks the game writing to Documents (its settings and saves). Setup can allow the game's exe only.", 5);
        else if (cfa == 1) add(kOk, L"Controlled folder access: the game is allowed");
    }
    // ---- Steam overlay (check2): the per-game setting, and what was really loaded last run (below)
    if (!steamManifest(g).empty()) {
        int so = steamOverlayForGame();
        if (so == 0) add(kOk, L"Steam overlay: off for this game");
        else if (so == 1) add(kWarn, L"Steam overlay: on for this game", L"Steam > Library > right-click Far Cry 3 Blood Dragon > Properties > General: untick \"Enable the Steam Overlay while in-game\".");
        else if (so == -1) add(kWarn, L"Steam overlay: not turned off for this game", L"Steam > Library > right-click Far Cry 3 Blood Dragon > Properties > General: untick \"Enable the Steam Overlay while in-game\".");
    }
    // ---- Xbox Game Bar recording (check2)
    {
        DWORD v = 0, n = sizeof v;
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR", L"AppCaptureEnabled", RRF_RT_REG_DWORD, nullptr, &v, &n) == ERROR_SUCCESS && v == 1)
            add(kInfo, L"Xbox Game Bar background recording is on", L"It hooks games too. If the game stutters, turn it off: Windows Settings > Gaming > Captures.");
    }
    // ---- the headset app (check2)
    {
        wstring xr = lower(openXrRuntime());
        if (xr.find(L"virtualdesktop") != wstring::npos || xr.find(L"virtual desktop") != wstring::npos) {
            if (processRunning(L"VirtualDesktop.Streamer.exe")) add(kOk, L"Virtual Desktop Streamer: running");
            else add(kInfo, L"Virtual Desktop Streamer: not running now", L"Start it (and connect the headset) before the game.");
        }
    }
    // ---- two copies of the game (check2)
    {
        vector<wstring> all = findGames();
        bool steam = false, ubi = false;
        for (auto& f : all) steam |= !steamManifest(f).empty(), ubi |= isUbiCopy(f);
        if (steam && ubi)
            add(kInfo, L"Steam and Ubisoft Connect copies both installed",
                L"Steam's Play button starts the Ubisoft Connect copy. Use the desktop shortcuts to pick the copy, and install the mod into each.");
    }
    // ---- compatibility settings on the exe (right-click > Properties > Compatibility)
    {
        wstring layers = regString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers", gameExe(g).c_str(), 0) + L" " +
                         regString(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers", gameExe(g).c_str(), KEY_WOW64_64KEY);
        wstring low = lower(layers);
        if (low.find(L"win") != wstring::npos || low.find(L"vista") != wstring::npos || low.find(L"xp") != wstring::npos)
            add(kWarn, L"Compatibility mode is set on the game's exe", L"Right-click bin\\fc3_blooddragon_d3d11.exe > Properties > Compatibility: untick \"Run this program in compatibility mode\".");
    }
    if (compatFixFound(g)) add(kInfo, L"Windows CPU compatibility fix: found", L"Fine: the mod must load as dinput8.dll then, and Install does that.");
    // ---- the last game run, as the mod saw it (bd175 and later write these)
    {
        wstring st = bin + L"\\fc3vr-state.ini";
        wchar_t la[MAX_PATH];  // the mod's fallback folder when bin can't be written
        if (!fileExists(st) && GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH) && fileExists(wstring(la) + L"\\BloodDragonVR\\fc3vr-state.ini"))
            st = wstring(la) + L"\\BloodDragonVR\\fc3vr-state.ini";
        if (!fileExists(st)) {
            add(kInfo, L"Last game run: none with this mod version yet", L"Start the game once, then check again: Setup will see how it went.");
        } else {
            wstring stage = stateValue(st, L"run", L"Stage"), build = stateValue(st, L"run", L"Build"), vr = stateValue(st, L"run", L"ReachedVR"),
                    why = stateValue(st, L"run", L"Why"), ovl = stateValue(st, L"run", L"Overlays");
            if (gameRunning()) add(kInfo, L"Game: running now", L"Close it to see how the run went.");
            else if (!stage.empty() && stage != L"exited")
                add(kFix, L"Last game run: ended during \"" + stage + L"\" (crash or forced close)",
                    L"Go through Setup tips: WON'T START, STAYS FLAT OR CRASHES AT START-UP. Still crashing? Make a problem report.");
            else if (vr == L"1") add(kOk, L"Last game run: VR worked, closed normally");
            else if (!vr.empty()) add(kFix, L"Last game run: VR didn't start", why.empty() ? L"See bin\\fc3vr.log, or make a problem report." : why);
            else add(kOk, L"Last game run: closed normally" + (build.empty() ? wstring() : L" (" + build + L")"));
            if (!ovl.empty()) add(kWarn, L"Loaded into the game last time: " + ovl, L"Overlays hook the same graphics as the mod. Turn them off for this game if it crashes or stutters.");
            if (stateValue(st, L"steps", L"EarlySize") == L"crashed")
                add(kInfo, L"Headset size check crashed once, now skipped", L"The mod uses the remembered size. Delete bin\\fc3vr-state.ini to try it again.");
        }
    }
    return out;
}

static wstring checkLabel(CheckState s) {
    return s == kOk ? L" OK " : s == kFix ? L"TODO" : s == kWarn ? L"WARN" : s == kInfo ? L"NOTE" : L" ?? ";
}
// Plain text, for the problem report.
static std::string checkText(const vector<CheckItem>& items) {
    std::string r;
    for (auto& c : items) {
        r += "[" + narrow(checkLabel(c.st)) + "] " + narrow(c.title) + "\r\n";
        if (!c.advice.empty() && c.st != kOk) r += "       " + narrow(c.advice) + "\r\n";
    }
    return r;
}

static void viewLines(const wstring& title, const vector<std::pair<wstring, WORD>>& lines);

static void checkFlow(bool afterInstall) {
    if (!afterInstall && !chooseGame()) return;
    auto done = [] { frame(L"Enter = Continue"); };
    for (;;) {
        frame(L"Checking...  please wait");
        box(20, 10, 40, 5, kBox, L"Check my PC");
        put(23, 12, L"Looking at your PC (a few seconds)...", A(WHITE, BLUE));
        flush();
        vector<CheckItem> items = checkPc(g_game);
        vector<std::pair<wstring, WORD>> lines;
        int todo = 0, warn = 0;
        for (auto& c : items) todo += c.st == kFix, warn += c.st == kWarn;
        lines.push_back({todo ? std::to_wstring(todo) + L" thing(s) to do" + (warn ? L", " + std::to_wstring(warn) + L" to look at" : L"") + L". Details under each line."
                              : warn ? std::to_wstring(warn) + L" thing(s) to look at, nothing that stops VR." : L"Everything Setup can check looks right.",
                         A(todo ? LRED : warn ? YELLOW : LGREEN, BLUE)});
        lines.push_back({L"", kItem});
        for (auto& c : items) {
            WORD at = c.st == kOk ? A(LGREEN, BLUE) : c.st == kFix ? A(LRED, BLUE) : c.st == kWarn ? A(YELLOW, BLUE) : A(LCYAN, BLUE);
            lines.push_back({L"[" + checkLabel(c.st) + L"] " + c.title, at});
            if (!c.advice.empty() && c.st != kOk)
                for (auto& w : wrap(c.advice, 64)) lines.push_back({L"       " + w, A(WHITE, BLUE)});
        }
        lines.push_back({L"", kItem});
        lines.push_back({L"Setup can't see Virtual Desktop's settings inside the headset, or other antivirus programs'", A(LGRAY, BLUE)});
        lines.push_back({L"history. The last game run (above) shows what really happened.", A(LGRAY, BLUE)});
        viewLines(L"Check my PC", lines);

        // What Setup can fix itself, one question for all.
        vector<const CheckItem*> fixable;
        for (auto& c : items) if (c.fix && c.st != kOk) fixable.push_back(&c);
        bool wantInstall = false;
        vector<wstring> text = {L"Setup can do these for you:"};
        for (auto* c : fixable) {
            if (c->fix == 3) { wantInstall = true; continue; }
            text.push_back(c->fix == 1 ? L"* NVIDIA Threaded optimization Off, for this game only"
                           : c->fix == 2 ? L"* Write the game's settings file, windowed"
                           : c->fix == 4 ? L"* Let your Windows user change files in the game's bin folder"
                                         : L"* Allow the game's exe in Controlled folder access");
        }
        if (wantInstall) text.push_back(L"* The rest need Install (1 on the main menu): it redoes the patch, lock, shortcut and mod file.");
        if (text.size() == 1 || (text.size() == 2 && wantInstall)) {
            if (wantInstall) dialog(L"Run Install", {text[1]}, {L"OK"}, kDlg, done);
            return;
        }
        int c = dialog(L"Fix it for me?", text, {L"Fix them", L"Not now"}, kDlg, done);
        if (c != 0) return;
        vector<wstring> res;
        for (auto* f : fixable) {
            if (f->fix == 1) {
                wstring e = nv::setThreadedOptimizationOff();
                res.push_back(e.empty() ? L"NVIDIA Threaded optimization: set Off for this game." : L"NVIDIA: " + e + L" Set it by hand (Setup tips).");
            } else if (f->fix == 4) {
                // Users group (S-1-5-32-545, any Windows language): modify, inherited, on bin only
                wchar_t sys[MAX_PATH];
                GetSystemDirectoryW(sys, MAX_PATH);
                const wstring b = binDir(g_game);
                runCapture(L"\"" + wstring(sys) + L"\\icacls.exe\" \"" + b + L"\" /grant *S-1-5-32-545:(OI)(CI)M", 15000);
                runCapture(L"\"" + wstring(sys) + L"\\icacls.exe\" \"" + b + L"\\*\" /grant *S-1-5-32-545:M /C", 30000);  // files already there
                res.push_back(normalUserCanWrite(b, true) ? L"bin folder: your Windows user can now save the mod's settings and log."
                                                          : L"bin folder: couldn't change its permissions.");
            } else if (f->fix == 5) {
                wstring exe = gameExe(g_game);
                for (size_t q = 0; (q = exe.find(L'\'', q)) != wstring::npos; q += 2) exe.insert(q, 1, L'\'');  // PowerShell quoting
                std::string o = powershell(L"Add-MpPreference -ControlledFolderAccessAllowedApplications '" + exe + L"'; 'ok'", 20000);
                res.push_back(o.find("ok") != std::string::npos && cfaAllows(gameExe(g_game)) ? L"Controlled folder access: the game is allowed."
                              : L"Controlled folder access: couldn't add it. Windows Security > Ransomware protection > Allow an app.");
            } else if (f->fix == 2) {
                wstring e = makeProfileIfNone(g_game);
                res.push_back(e.empty() || e == L"there" ? L"Game settings file: written, windowed." : L"Game settings file: " + e);
            }
        }
        res.push_back(L"");
        res.push_back(L"Checking again...");
        dialog(L"Done", res, {L"OK"}, kDlg, done);
    }
}
