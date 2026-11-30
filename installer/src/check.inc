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
    int fix = 0;  // 1 = NVIDIA threaded optimization, 2 = game settings file, 3 = run Install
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
        lines.push_back({L"Setup can't see: Virtual Desktop's OpenXR choice inside the headset app, the Steam overlay", A(LGRAY, BLUE)});
        lines.push_back({L"setting, or antivirus rules. The last game run shows most of those.", A(LGRAY, BLUE)});
        viewLines(L"Check my PC", lines);

        // What Setup can fix itself, one question for all.
        vector<const CheckItem*> fixable;
        for (auto& c : items) if (c.fix && c.st != kOk) fixable.push_back(&c);
        bool wantInstall = false;
        vector<wstring> text = {L"Setup can do these for you:"};
        for (auto* c : fixable) {
            if (c->fix == 3) { wantInstall = true; continue; }
            text.push_back(c->fix == 1 ? L"* NVIDIA Threaded optimization Off, for this game only" : L"* Write the game's settings file, windowed");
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
