// assist1: "Get help". Three ways to get help with a problem Check my PC didn't solve:
//   Ask an AI      a short report (with a briefing about the mod) on the clipboard, for any AI chat, free ones too.
//   GitHub report  the full problem report, as before.
//   Expert         a brief for a coding AI that may change the mod's code. Behind a warning; the brief makes the AI
//                  explain the risks and wait for the player's OK first. Setup itself never runs AI-written code.
// Nothing is sent anywhere by Setup: the player pastes the text themselves. Reports have the user and PC name removed.
// Included by setup.cpp after reportFlow.

// The log's important parts: its start (build, PC, headset), lines that mention a problem, and its end (the last run).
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
    const size_t kHead = 40, kTail = 200, kMid = 60;
    std::string r;
    auto add = [&](const std::string& l) { r += l + "\r\n"; };
    if (lines.size() <= kHead + kTail + 20) {
        for (auto& l : lines) add(l);
    } else {
        for (size_t i = 0; i < kHead; i++) add(lines[i]);
        static const char* kWords[] = {"fail", "error", "crash", "can't", "cannot", "not found", "missing", "warn", "blocked",
                                       "overlay", "exception", "another mod", "not patched", "disabled", "off:"};
        vector<size_t> mid;
        for (size_t i = kHead; i < lines.size() - kTail && mid.size() < kMid; i++) {
            std::string l = lines[i];
            for (auto& c : l) c = (char)tolower((unsigned char)c);
            for (auto w : kWords) if (l.find(w) != std::string::npos) { mid.push_back(i); break; }
        }
        add("... (" + std::to_string(lines.size() - kHead - kTail) + " lines in the middle left out; " + std::to_string(mid.size()) +
            " that mention a problem follow) ...");
        for (size_t i : mid) add(lines[i]);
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
