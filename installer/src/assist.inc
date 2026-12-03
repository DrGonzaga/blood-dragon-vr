// assist1: "Get help". Three ways to get help with a problem Check my PC didn't solve:
//   Ask an AI      a short report (with a briefing about the mod) on the clipboard, for any AI chat, free ones too.
//   GitHub report  the full problem report, as before.
//   Expert         a brief for a coding AI that may change the mod's code. Behind a warning; the brief makes the AI
//                  explain the risks and wait for the player's OK first. Setup itself never runs AI-written code.
// Nothing is sent anywhere by Setup: the player pastes the text themselves. Reports have the user and PC name removed.
// Included by setup.cpp after reportFlow.

// The log's important parts, from the LAST game run only (the log keeps earlier runs too): its start (build, PC,
// headset), the lines that mention a problem (repeats folded: numbers and addresses don't count as different), and
// its end (how the run went).
static std::string trimmedLog(const wstring& p) {
    std::string d;
    if (!readFile(p, d)) return "(not there)\r\n";
    vector<std::string> lines;
    size_t s = 0;
    while (s < d.size()) {
        size_t e = d.find('\n', s);
        if (e == std::string::npos) e = d.size();
        std::string l = d.substr(s, e - s);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.size() > 300) l = l.substr(0, 300) + " ...";
        lines.push_back(l);
        s = e + 1;
    }
    // each run starts with "fc3vr phase6 <build> loaded as ..."
    size_t first = 0;
    int runs = 0;
    for (size_t i = 0; i < lines.size(); i++)
        if (lines[i].find("fc3vr phase6 ") != std::string::npos && lines[i].find(" loaded as ") != std::string::npos) first = i, runs++;
    std::string r;
    auto add = [&](const std::string& l) { r += l + "\r\n"; };
    if (runs > 1) add("(" + std::to_string(runs - 1) + " earlier game run(s), " + std::to_string(first) + " lines, left out: this is the last run)");
    const size_t kHead = 60, kTail = 150, kMid = 40;
    size_t n = lines.size() - first;
    if (n <= kHead + kTail + 20) {
        for (size_t i = first; i < lines.size(); i++) add(lines[i]);
    } else {
        for (size_t i = first; i < first + kHead; i++) add(lines[i]);
        static const char* kWords[] = {"fail", "error", "crash", "can't", "cannot", "not found", "missing", "warn", "blocked",
                                       "exception", "another mod", "not patched", "disabled", "did not answer", "doesn't match"};
        vector<std::string> mid, seen;
        size_t matched = 0;
        for (size_t i = first + kHead; i < lines.size() - kTail; i++) {
            std::string l = lines[i];
            for (auto& c : l) c = (char)tolower((unsigned char)c);
            bool hit = false;
            for (auto w : kWords) if (l.find(w) != std::string::npos) { hit = true; break; }
            if (!hit) continue;
            matched++;
            // the same message again (only numbers or addresses differ): keep the first
            size_t t = l.find("] ");
            std::string key = t == std::string::npos ? l : l.substr(t + 2);
            for (auto& c : key) if (isxdigit((unsigned char)c)) c = '#';
            if (std::find(seen.begin(), seen.end(), key) != seen.end()) continue;
            seen.push_back(key);
            if (mid.size() < kMid) mid.push_back(lines[i]);
        }
        add("... (" + std::to_string(n - kHead - kTail) + " lines in the middle left out; " + std::to_string(matched) +
            " mention a problem, " + std::to_string(mid.size()) + " different ones follow) ...");
        for (auto& l : mid) add(l);
        add("... (the end of the log) ...");
        for (size_t i = lines.size() - kTail; i < lines.size(); i++) add(lines[i]);
    }
    const size_t kMax = 40000;  // keeps the whole paste inside what free AI chats take
    if (r.size() > kMax) r = "(start cut to keep the report short)\r\n" + r.substr(r.size() - kMax);
    return r;
}

static bool copyToClipboard(const std::string& text) {
    wstring w = utf8(text);
    if (!OpenClipboard(GetConsoleWindow())) return false;
    bool ok = false;
    EmptyClipboard();
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
    if (h) {
        void* p = GlobalLock(h);
        if (p) {
            memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(h);
            ok = SetClipboardData(CF_UNICODETEXT, h) != nullptr;
        }
        if (!ok) GlobalFree(h);
    }
    CloseClipboard();
    return ok;
}

// Writes text to the desktop and the clipboard. Returns the file's path ("" if it couldn't be written).
static wstring deliverText(const std::string& text, const wchar_t* namePrefix, bool* copied) {
    *copied = copyToClipboard(text);
    wchar_t desk[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desk))) return {};
    wstring out = wstring(desk) + L"\\" + namePrefix + stamp() + L".txt";
    return writeFile(out, text.data(), text.size(), nullptr) ? out : wstring();
}

static void aiFlow() {
    auto done = [] { frame(L"Enter = Continue"); };
    frame(L"Making the report...  please wait");
    box(20, 10, 40, 5, kBox, L"Ask an AI");
    put(23, 12, L"Looking at your PC (a few seconds)...", A(WHITE, BLUE));
    flush();
    std::string text = resourceString(IDR_AIBRIEF) + reportText(g_game, true);
    bool copied = false;
    wstring out = deliverText(text, L"BloodDragonVR-ask-AI-", &copied);
    if (!copied && out.empty()) {
        dialog(L"Report not made", {L"Setup couldn't copy the report or write it to your desktop."}, {L"OK"}, kErr, done);
        return;
    }
    vector<wstring> lines;
    if (copied) lines.push_back(L"The short report is copied. Now:");
    else lines.push_back(L"Setup couldn't copy it, but it's on your desktop: open it, select all (Ctrl+A), copy (Ctrl+C). Then:");
    lines.push_back(L"1. Open ChatGPT, Claude or Gemini in your browser (a free account is fine).");
    lines.push_back(L"2. Paste (Ctrl+V) and send. Answer its questions and try its steps one at a time.");
    if (text.size() > 30000) lines.push_back(L"Too long for the chat? Attach the file from your desktop instead.");
    lines.push_back(L"");
    lines.push_back(L"Your user name and PC name are taken out. Saved as " + (out.empty() ? L"(not saved)" : fileName(out)) + L".");
    lines.push_back(L"An AI can be wrong. Never turn antivirus off or download \"fixes\" from other sites because it said so.");
    dialog(L"Ask an AI", lines, {L"OK"}, kDlg, done);
}

static void expertFlow() {
    auto done = [] { frame(L"Enter = Continue"); };
    int c = dialog(L"Expert: let a coding AI change the mod?", {
        L"This makes a brief for a coding AI (Claude Code, OpenAI Codex...) that may change the mod's code and build you a test version.",
        L"",
        L"* It often won't work: expect crashes or a black headset. Only you can test it, in VR.",
        L"* Antivirus may flag a self-built DLL. Don't turn antivirus off.",
        L"* A changed build isn't supported: the author can only help with official releases.",
        L"* For people who are comfortable with code. Otherwise use Ask an AI or a GitHub report.",
        L"",
        L"Setup only writes the brief; it never runs AI-written code. Install puts the official mod back any time."},
        {L"Go back", L"I understand"}, kErr, done, 0);
    if (c != 1) return;
    frame(L"Making the brief...  please wait");
    box(20, 10, 40, 5, kBox, L"Expert brief");
    put(23, 12, L"Looking at your PC (a few seconds)...", A(WHITE, BLUE));
    flush();
    std::string text = resourceString(IDR_AIEXPERT) + reportText(g_game, true);
    bool copied = false;
    wstring out = deliverText(text, L"BloodDragonVR-expert-brief-", &copied);
    if (!copied && out.empty()) {
        dialog(L"Brief not made", {L"Setup couldn't copy the brief or write it to your desktop."}, {L"OK"}, kErr, done);
        return;
    }
    dialog(L"Expert brief", {
        copied ? L"The brief is copied, and saved on your desktop as " + (out.empty() ? L"(not saved)" : fileName(out)) + L"."
               : L"It's on your desktop as " + fileName(out) + L".",
        L"",
        L"Paste it into a coding AI working in a folder on your PC. It will explain the risks first and wait for you to "
        L"agree. Keep the backup it makes. To undo everything: Setup > Install."},
        {L"OK"}, kDlg, done);
}

static void helpFlow() {
    int sel = 0;
    for (;;) {
        vector<wstring> items = {L"1  Ask an AI  (copies a short report for ChatGPT, Claude...)",
                                 L"2  Problem report for GitHub  (the full report)",
                                 L"3  Expert: brief for a coding AI  (risky, read first)", L"4  Back"};
        int c = menu(L"Get help", items, sel, 12, 66, mainBackground);
        if (c < 0 || c == 3) return;
        sel = c;
        if (c == 0) aiFlow();
        else if (c == 1) reportFlow();
        else if (c == 2) expertFlow();
    }
}
