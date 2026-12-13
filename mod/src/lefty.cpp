// mroom1 (DrGonzaga 5 Dec: "time for a proper left handed mode", from the FC3 project's lefty1/lefty2 notes): the words.
// Left-handed, the mod works in a mirrored room with the hands swapped (xr.cpp), so everything it says about a hand, a
// side of the body or a Quest control means the other one for the player. Rather than a second copy of every text, the
// words are turned round where text is shown:
//   - everything drawn through ImGui (debug menu, VR menu): LeftyImFilter, called from ImFont::CalcTextSizeA and
//     ImFont::RenderText (third_party/imgui/imgui_draw.cpp); English only (the menus are English):
//     hand words (left <-> right, "L grip" <-> "R grip", LT <-> RT) and the Quest's face buttons (A <-> X, B <-> Y);
//   - the training prompts the game shows (bdvr-prompts*.txt, prompts.cpp): LeftyPromptSwap, per language
//     (DrGonzaga 5 Dec: "if left handed is selected in the VR menu, the training prompts change as well");
//   - names of things that are NOT mirrored (the game pad's buttons) go through LeftyText once at the source
//     (input.cpp InputOutputName), so the filter turns them back.
// Right-handed: nothing here runs past the first test.
// (FC3 lefty.cpp, plus: wrist/palm/cont after L/R, LT <-> RT, "right?" kept, short names, the prompt languages.)
#include <string.h>
#include <wchar.h>

#include "fc3vr.h"

volatile bool g_leftyTextHold;  // the ImGui filter is held off while true (nothing in Blood Dragon sets it yet)

namespace {

inline bool Al(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline bool Dg(char c) { return c >= '0' && c <= '9'; }
inline char Lo(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

// the word at p (case-insensitive) is w, and ends there
bool Is(const char *p, const char *e, const char *w) {
    for (; *w; ++w, ++p)
        if (p >= e || Lo(*p) != *w) return false;
    return p >= e || !(Al(*p) || Dg(*p));
}
// the word starting at p begins with w
bool Starts(const char *p, const char *e, const char *w) {
    for (; *w; ++w, ++p)
        if (p >= e || Lo(*p) != *w) return false;
    return true;
}
bool OneOf(const char *p, const char *e, const char *const *list) {
    for (; *list; ++list)
        if (Is(p, e, *list)) return true;
    return false;
}

// "left" / "right" that are not about a hand or a side of the body: "none left", "left off", "right after", "left eye"
// (the eyes are the real ones), "D-pad left", "turn right", "left-handed".
const char *const kPrev[] = {"none", "arrows", "numbers", "candidates", "are", "is", "i", "hook", "gun", "overlay", "sits", "looks", "gpu",
                             "cpu", "pad", "seconds", "s", "time", "nothing", "was", "were", "been", "be", "stay", "stays", "ms", "bullets",
                             "shots", "rounds", "ammo", "turn", "turns", "turned", "stick", "all", "just", "wheel", "what", "whats",
                             "draw", "string", nullptr};  // mroom1: "one draw left", "string left to the game" (debug menu status)
const char *const kNext[] = {"off", "out", "in", "where", "under", "after", "away", "now", "eye", "eyes", "handed", "over", "before",
                             "next", "up", "there", "here", "on", "alone", "as", "behind", "bumper", nullptr};
// "L grip", "R-STICK UP", "ROTATE L WRIST UP", "L CONT." (mroom1: wrist, palm, cont added)
const char *const kLR[] = {"grip", "trigger", "thumb", "stick", "hand", "controller", "wrist", "palm", "cont", nullptr};
// "A" is the button, not the word ("A sniper ..."), next to one of these
const char *const kAPrev[] = {"press", "hold", "tap", "pressing", "holding", "tapping", "the", "and", "or", "with", "then", "button", "quest", nullptr};
const char *const kANext[] = {"to", "or", "and", "for", "is", "button", "again", "twice", "once", "while", "when", "zooms", "switches",
                              "cycles", "pressed", "switch", "icon", "finishes", "cancels", "closes", "opens", "throws", nullptr};

// The Quest's face buttons named in a text: a capital A, B, X or Y standing alone. B, X and Y always; A by its neighbours.
bool FaceButton(const char *b, const char *e, const char *p) {
    if (*p != 'A' && *p != 'B' && *p != 'X' && *p != 'Y') return false;
    if (p > b && (Al(p[-1]) || Dg(p[-1]) || p[-1] == '%' || p[-1] == '\'')) return false;
    if (p + 1 < e && (Al(p[1]) || Dg(p[1]) || p[1] == '\'')) return false;
    if (*p != 'A') return true;
    const char *a = p + 1;
    if (a >= e || strchr(":,.)+/;", *a)) return true;
    while (a < e && *a == ' ') ++a;
    if (a < e && strchr("+/-(", *a)) return true;
    if (OneOf(a, e, kANext)) return true;
    const char *q = p;
    while (q > b && q[-1] == ' ') --q;
    if (q > b && strchr("+/(", q[-1])) return true;
    const char *pe = q;
    while (q > b && Al(q[-1])) --q;
    for (const char *const *l = kAPrev; *l; ++l)
        if (Is(q, pe, *l) && (int)strlen(*l) == pe - q) return true;
    return false;
}

// b..e with the hand words turned round into out (cap bytes, no terminator added); the length, or -1 = nothing to change
int Swap(const char *b, const char *e, char *out, int cap) {
    int n = 0;
    bool any = false;
    for (const char *p = b; p < e;) {
        const bool start = p == b || !(Al(p[-1]) || Dg(p[-1]));
        if (start && (*p == 'l' || *p == 'L' || *p == 'r' || *p == 'R')) {
            const bool L = Lo(*p) == 'l';
            const int len = L ? 4 : 5;
            if (Is(p, e, L ? "left" : "right")) {
                // the word before (skipping blanks) and the word after (skipping blanks and a hyphen)
                const char *q = p;
                while (q > b && q[-1] == ' ') --q;
                const char *pe = q;
                while (q > b && (Al(q[-1]) || Dg(q[-1]))) --q;
                const char *a = p + len;
                while (a < e && (*a == ' ' || *a == '-')) ++a;
                bool keep = OneOf(a, e, kNext);
                {   // mroom1: "..., RIGHT? RIGHT?" (the prompts file) is not a hand
                    const char *qm = p + len;
                    while (qm < e && *qm == ' ') ++qm;
                    if (qm < e && *qm == '?') keep = true;
                }
                {   // a pair is a direction, not a hand: "left/right", "left or right", "right and left"
                    const char *oth = L ? "right" : "left";
                    const int ol = L ? 5 : 4;
                    const char *g = p + len;
                    for (int k = 0; k < 5 && g < e && strchr(" /orand&,", *g); ++k)
                        if (++g < e && Is(g, e, oth)) keep = true;
                    g = p;
                    for (int k = 0; k < 5 && g > b && strchr(" /orand&,", g[-1]); ++k)
                        if (--g - b >= ol && Is(g - ol, g, oth) && (g - ol == b || !Al(g[-ol - 1]))) keep = true;
                }
                if (!keep && q < pe) {
                    if (Dg(pe[-1])) keep = L;  // "12 left" stays; "0.05 right" (a place) turns
                    else {
                        const char *w = q;
                        const char *const *l = kPrev;
                        for (; *l && !keep; ++l) keep = Is(w, pe, *l) && (int)strlen(*l) == pe - w;
                    }
                }
                if (!keep) {
                    const char *to = L ? "right" : "left";
                    const int tl = L ? 5 : 4;
                    if (n + tl > cap) return -1;
                    const bool up0 = p[0] < 'a', up1 = p[1] < 'a';
                    for (int i = 0; i < tl; ++i) out[n++] = (i == 0 ? up0 : up1) ? to[i] - 32 : to[i];
                    p += len, any = true;
                    continue;
                }
            } else if ((*p == 'L' || *p == 'R') && p + 2 < e && (p[1] == ' ' || p[1] == '-')) {  // "L grip", "R-STICK UP"
                const char *a = p + 2;
                bool hit = false;
                for (const char *const *l = kLR; *l && !hit; ++l) hit = Starts(a, e, *l);
                if (hit) {
                    if (n + 1 > cap) return -1;
                    out[n++] = *p == 'L' ? 'R' : 'L', ++p, any = true;
                    continue;
                }
            } else if ((*p == 'L' || *p == 'R') && p + 1 < e && p[1] == 'T' && (p + 2 >= e || !(Al(p[2]) || Dg(p[2]) || p[2] == '\''))) {
                if (n + 1 > cap) return -1;  // mroom1: the Quest triggers, "LT to steady", "RT / LT"
                out[n++] = *p == 'L' ? 'R' : 'L', ++p, any = true;
                continue;
            }
        }
        if (n + 1 > cap) return -1;
        if (start && FaceButton(b, e, p)) out[n++] = *p == 'A' ? 'X' : *p == 'X' ? 'A' : *p == 'B' ? 'Y' : 'B', ++p, any = true;
        else out[n++] = *p++;
    }
    return any ? n : -1;
}

thread_local char tl_ring[8][192];
thread_local int tl_at;
thread_local char tl_im[8192];

// ---- the training prompts (bdvr-prompts*.txt): wide text, one rule set per language ----

inline bool WAl(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7) || (c >= 0x400 && c <= 0x4FF);
}
inline bool WDg(wchar_t c) { return c >= L'0' && c <= L'9'; }
inline bool WWord(wchar_t c) { return WAl(c) || WDg(c); }
inline bool WApos(wchar_t c) { return c == L'\'' || c == 0x2019; }
wchar_t WLo(wchar_t c) {
    if (c >= L'A' && c <= L'Z') return c + 32;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
    if (c >= 0x410 && c <= 0x42F) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) return c | 1;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c & 1) ? c + 1 : c;
    return c;
}
wchar_t WUp(wchar_t c) {
    if (c >= L'a' && c <= L'z') return c - 32;
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 32;
    if (c >= 0x430 && c <= 0x44F) return c - 32;
    if (c >= 0x450 && c <= 0x45F) return c - 80;
    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) return c & ~1;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c & 1) ? c : c - 1;
    return c;
}
// s[0..n) (any case) is w (lower case)
bool WEq(const wchar_t *s, int n, const wchar_t *w) {
    int i = 0;
    for (; i < n && w[i]; ++i)
        if (WLo(s[i]) != w[i]) return false;
    return i == n && !w[i];
}
// s[0..n) begins with w (lower case)
bool WStarts(const wchar_t *s, int n, const wchar_t *w) {
    int i = 0;
    for (; w[i]; ++i)
        if (i >= n || WLo(s[i]) != w[i]) return false;
    return true;
}
bool WOneOf(const wchar_t *s, int n, const wchar_t *const *l) {
    for (; l && *l; ++l)
        if (WEq(s, n, *l)) return true;
    return false;
}
bool WExact(const wchar_t *s, int n, const wchar_t *w) {  // case-sensitive
    return w && (int)wcslen(w) == n && !wcsncmp(s, w, n);
}

struct Lang {
    const wchar_t *stem[2];          // lower case: left, right ("sinistr", "destr")
    const wchar_t *const *ends;      // the endings either stem takes (lower case; "" = the bare stem)
    const wchar_t *abbr[2];          // a capital abbreviation after a word ("STICK SX"), or none
    const wchar_t *pre[2];           // a capital letter before a control word ("L-GAŁKA", "P-GAŁKA"), or none
    const wchar_t *const *preWords;  // the control words after pre (beginnings, lower case)
    const wchar_t *const *menu;      // the menu button (only on the real left controller: the word next to it stays)
    const wchar_t *const *press;     // verbs before a face button ("PULSA A")
    bool yIsAnd;                     // Spanish: Y is "and"; only next to a button cue
    bool french;                     // gauche <-> droit / droite, by the noun before
};
const wchar_t *const kItEnds[] = {L"o", L"a", L"i", L"e", nullptr};
const wchar_t *const kEsEnds[] = {L"o", L"a", L"os", L"as", nullptr};
const wchar_t *const kDeEnds[] = {L"e", L"en", L"er", L"es", L"em", L"s", nullptr};
const wchar_t *const kPlEnds[] = {L"y", L"a", L"\x0105", L"e", L"ej", L"ego", L"emu", L"ym", L"ymi", L"ych", L"i", nullptr};
const wchar_t *const kRuEnds[] = {L"\x044b\x0439", L"\x0430\x044f", L"\x043e\x0435", L"\x043e\x0433\x043e", L"\x043e\x0439", L"\x0443\x044e",
                                  L"\x044b\x043c", L"\x043e\x043c", L"\x044b\x0435", L"\x044b\x0445", L"\x043e\x043c\x0443",
                                  L"\x044b\x043c\x0438", L"\x043e\x044e", nullptr};
const wchar_t *const kMenu[] = {L"menu", L"men\x00fa", L"men\x00fc", L"\x043c\x0435\x043d\x044e", nullptr};
const wchar_t *const kDePre[] = {L"stick", L"grip", L"hand", L"controller", L"trigger", L"abzug", L"daumen", nullptr};
const wchar_t *const kPlPre[] = {L"ga\x0142k", L"grip", L"kontroler", L"nadgarst", L"d\x0142o", L"r\x0119k", L"r\x0119c", L"spust", L"trigger", L"stick", nullptr};
const wchar_t *const kItPress[] = {L"premi", L"premere", L"premendo", L"tieni", L"tenere", L"premuto", L"clicca", L"tasto", L"pulsante", nullptr};
const wchar_t *const kFrPress[] = {L"appuyez", L"appuyer", L"sur", L"maintenez", L"maintenir", L"touche", L"bouton", nullptr};
const wchar_t *const kDePress[] = {L"dr\x00fc" L"cke", L"dr\x00fc" L"cken", L"halte", L"halten", L"tippe", L"taste", L"knopf", nullptr};
const wchar_t *const kEsPress[] = {L"pulsa", L"pulsar", L"pulsando", L"mant\x00e9n", L"mantener", L"presiona", L"bot\x00f3n", nullptr};
const wchar_t *const kPlPress[] = {L"naci\x015bnij", L"przytrzymaj", L"wci\x015bnij", L"przycisk", L"wciskaj\x0105" L"c", L"naciskaj\x0105" L"c", nullptr};
const wchar_t *const kRuPress[] = {L"\x043d\x0430\x0436\x043c\x0438\x0442\x0435", L"\x0443\x0434\x0435\x0440\x0436\x0438\x0432\x0430\x0439\x0442\x0435",
                                   L"\x043d\x0430\x0436\x0430\x0432", L"\x043a\x043d\x043e\x043f\x043a\x0443", nullptr};
// French nouns that are feminine (the word before gauche decides droit / droite)
const wchar_t *const kFrFem[] = {L"main", L"mains", L"manette", L"manettes", L"paume", L"paumes", L"\x00e9paule", L"\x00e9paules", L"hanche", L"hanches",
                                 L"g\x00e2" L"chette", L"g\x00e2" L"chettes", L"tempe", L"oreille", L"poche", L"ceinture", L"joue", L"partie",
                                 L"touche", L"commande", L"jambe", L"cuisse", L"t\x00ea" L"te", nullptr};

enum { kEn, kFr, kDe, kIt, kPl, kRu, kEs, kLangs };
const Lang kLang[kLangs] = {
    /* English: the narrow engine (Swap) */ {},
    /* French */ {{L"gauche", L"droit"}, nullptr, {L"G", L"D"}, {}, nullptr, kMenu, kFrPress, false, true},
    /* German */ {{L"link", L"recht"}, kDeEnds, {}, {L"L", L"R"}, kDePre, kMenu, kDePress, false, false},
    /* Italian */ {{L"sinistr", L"destr"}, kItEnds, {L"SX", L"DX"}, {}, nullptr, kMenu, kItPress, false, false},
    /* Polish */ {{L"lew", L"praw"}, kPlEnds, {}, {L"L", L"P"}, kPlPre, kMenu, kPlPress, false, false},
    /* Russian */ {{L"\x043b\x0435\x0432", L"\x043f\x0440\x0430\x0432"}, kRuEnds, {}, {}, nullptr, kMenu, kRuPress, false, false},
    /* Spanish */ {{L"izquierd", L"derech"}, kEsEnds, {L"IZQ", L"DER"}, {}, nullptr, kMenu, kEsPress, true, false},
};

// the word before s[i] (skipping blanks and hyphens) in s[b..): its start and length (0 = none)
int WPrev(const wchar_t *s, int b, int i, int *at) {
    int q = i;
    while (q > b && (s[q - 1] == L' ' || s[q - 1] == L'-')) --q;
    int pe = q;
    while (q > b && WWord(s[q - 1])) --q;
    *at = q;
    return pe - q;
}
// the word after s[i] (skipping blanks and hyphens), up to e
int WNext(const wchar_t *s, int i, int e, int *at) {
    int a = i;
    while (a < e && (s[a] == L' ' || s[a] == L'-')) ++a;
    int q = a;
    while (q < e && WWord(s[q])) ++q;
    *at = a;
    return q - a;
}
// a face button letter at s[p] (standalone) is meant as the button: B, X (and Y) always, A (and Spanish Y) by a cue
bool WFaceCue(const Lang &L, const wchar_t *s, int b, int e, int p) {
    const wchar_t c = s[p];
    if (c == L'B' || c == L'X' || (c == L'Y' && !L.yIsAnd)) return true;
    int a = p + 1;
    if (a >= e || wcschr(L":,.)+/;", s[a])) return true;
    while (a < e && s[a] == L' ') ++a;
    if (a < e && wcschr(L"+/(", s[a])) return true;
    int q = p;
    while (q > b && s[q - 1] == L' ') --q;
    if (q > b && wcschr(L"+/(", s[q - 1])) return true;
    int at, n = WPrev(s, b, p, &at);
    return n && WOneOf(s + at, n, L.press);
}
// copy w (lower case) into out in the case of the word s[0..n): ALL CAPS, Capitalised or lower
int WCased(const wchar_t *s, int n, const wchar_t *w, wchar_t *out) {
    bool allUp = true;
    for (int i = 0; i < n; ++i)
        if (WAl(s[i]) && WUp(s[i]) != s[i]) allUp = false;
    const bool first = WUp(s[0]) == s[0] && WLo(s[0]) != s[0];
    int k = 0;
    for (; w[k]; ++k) out[k] = allUp || (k == 0 && first) ? WUp(w[k]) : w[k];
    return k;
}
// One piece of a prompt (no tags, tokens or line breaks in it) in a language other than English.
// Returns the new length (into out), or -1 when nothing changed.
int WSwap(const Lang &L, const wchar_t *s, int b, int e, wchar_t *out, int cap) {
    int n = 0;
    bool any = false;
    for (int p = b; p < e;) {
        const bool start = p == b || !(WWord(s[p - 1]) || WApos(s[p - 1]) || s[p - 1] == L'%');
        if (!start || !WAl(s[p])) {
            if (n >= cap) return -1;
            out[n++] = s[p++];
            continue;
        }
        int q = p;
        while (q < e && WWord(s[q])) ++q;
        const int wn = q - p;
        const bool apos = q < e && WApos(s[q]);  // "L'ALTO", "D'EQUILIBRIO": not a hand word
        wchar_t rep[48];
        int rn = -1;  // the replacement word, or -1 = keep
        int pat, pn = WPrev(s, b, p, &pat), nat, nn = WNext(s, q, e, &nat);
        const bool menuNear = (pn && WOneOf(s + pat, pn, L.menu)) || (nn && WOneOf(s + nat, nn, L.menu));
        if (!apos && wn == 2 && (s[p] == L'L' || s[p] == L'R') && s[p + 1] == L'T') {  // the Quest triggers
            rep[0] = s[p] == L'L' ? L'R' : L'L', rep[1] = L'T', rn = 2;
        } else if (!apos && wn == 1 && (s[p] == L'A' || s[p] == L'B' || s[p] == L'X' || s[p] == L'Y')) {
            if (WFaceCue(L, s, b, e, p)) rep[0] = s[p] == L'A' ? L'X' : s[p] == L'X' ? L'A' : s[p] == L'B' ? L'Y' : L'B', rn = 1;
        } else if (!apos && L.pre[0] && wn == 1 && (WExact(s + p, 1, L.pre[0]) || WExact(s + p, 1, L.pre[1])) && q < e &&
                   (s[q] == L' ' || s[q] == L'-')) {  // "L-GAŁKA", "R-STICK", "L HANDGELENK" (not "L MENÜ")
            bool hit = false;
            for (const wchar_t *const *w = L.preWords; *w && !hit; ++w) hit = nn && WStarts(s + nat, nn, *w);
            if (hit && !menuNear) rep[0] = WExact(s + p, 1, L.pre[0]) ? L.pre[1][0] : L.pre[0][0], rn = 1;
        } else if (!apos && L.abbr[0] && (WExact(s + p, wn, L.abbr[0]) || WExact(s + p, wn, L.abbr[1]))) {  // "STICK SX", "GRIP G"
            if (pn && !menuNear) {
                const wchar_t *to = WExact(s + p, wn, L.abbr[0]) ? L.abbr[1] : L.abbr[0];
                rn = (int)wcslen(to);
                wmemcpy(rep, to, rn);
            }
        } else if (L.french) {  // gauche(s) <-> droit / droite(s)
            const bool g = WStarts(s + p, wn, L"gauche"), d = WStarts(s + p, wn, L"droit");
            const int sl = g ? 6 : 5;
            const wchar_t *rest = s + p + sl;
            const int rl = wn - sl;
            const bool okG = g && (rl == 0 || (rl == 1 && WLo(rest[0]) == L's'));
            const bool okD = d && (rl == 0 || WEq(rest, rl, L"e") || WEq(rest, rl, L"s") || WEq(rest, rl, L"es"));
            const bool tout = pn && WEq(s + pat, pn, L"tout");  // "tout droit" = straight on
            if ((okG || okD) && !menuNear && !tout) {
                const bool plural = rl && WLo(rest[rl - 1]) == L's';
                wchar_t w[12];
                if (okG) wcscpy(w, (pn && WOneOf(s + pat, pn, kFrFem)) ? L"droite" : L"droit");
                else wcscpy(w, L"gauche");
                if (plural) wcscat(w, L"s");
                rn = WCased(s + p, wn, w, rep);
            }
        } else if (L.stem[0]) {  // stem + an ending: "SINISTRO" <-> "DESTRO", "LINKEN" <-> "RECHTEN"
            for (int k = 0; k < 2 && rn < 0; ++k) {
                const int sl = (int)wcslen(L.stem[k]);
                if (wn <= sl - 1 || !WStarts(s + p, wn, L.stem[k])) continue;
                const wchar_t *rest = s + p + sl;
                const int rl = wn - sl;
                if (!(rl == 0 ? WOneOf(rest, 0, L.ends) : WOneOf(rest, rl, L.ends)) || menuNear) continue;
                rn = WCased(s + p, wn, L.stem[1 - k], rep);
                if (rn + rl > 47) { rn = -1; break; }
                wmemcpy(rep + rn, rest, rl), rn += rl;  // the ending as written
            }
        }
        if (rn >= 0) {
            if (n + rn > cap) return -1;
            wmemcpy(out + n, rep, rn), n += rn, any = true;
        } else {
            if (n + wn > cap) return -1;
            wmemcpy(out + n, s + p, wn), n += wn;
        }
        p = q;
    }
    return any ? n : -1;
}
// English pieces go through the menu's engine (UTF-8; nothing but ASCII letters is ever changed)
int ESwap(const wchar_t *s, int b, int e, wchar_t *out, int cap) {
    static thread_local char u[8192], o[8192];
    int un = 0;
    for (int i = b; i < e; ++i) {
        unsigned c = (unsigned)s[i];
        if (un + 3 > (int)sizeof u) return -1;
        if (c < 0x80) u[un++] = (char)c;
        else if (c < 0x800) u[un++] = (char)(0xC0 | c >> 6), u[un++] = (char)(0x80 | (c & 63));
        else u[un++] = (char)(0xE0 | (c >> 12 & 15)), u[un++] = (char)(0x80 | (c >> 6 & 63)), u[un++] = (char)(0x80 | (c & 63));
    }
    const int on = Swap(u, u + un, o, sizeof o);
    if (on < 0) return -1;
    int n = 0;
    for (int i = 0; i < on;) {
        unsigned c = (unsigned char)o[i];
        if (n >= cap) return -1;
        if (c < 0x80) out[n++] = (wchar_t)c, i += 1;
        else if (c < 0xE0) out[n++] = (wchar_t)((c & 31) << 6 | (o[i + 1] & 63)), i += 2;
        else out[n++] = (wchar_t)((c & 15) << 12 | (o[i + 1] & 63) << 6 | (o[i + 2] & 63)), i += 3;
    }
    return n;
}

}  // namespace

// A text with its hand words and face buttons turned round (left-handed only; the text itself otherwise). The result lives in one of
// eight per-thread buffers: use it straight away.
const char *LeftyText(const char *s) {
    if (!XrLefty() || !s) return s;
    char *o = tl_ring[tl_at];
    const int n = Swap(s, s + strlen(s), o, 191);
    if (n < 0) return s;
    o[n] = 0, tl_at = (tl_at + 1) & 7;
    return o;
}
// mroom1: a name shown through ImGui that is too short for the filter (under 4 bytes: "A", "LT"), turned here instead
const char *LeftyShort(const char *s) { return s && strlen(s) < 4 ? LeftyText(s) : s; }
// mroom1: a name of something NOT mirrored (the game pad's buttons), turned once so the filter turns it back
const char *LeftyPre(const char *s) { return s && strlen(s) >= 4 ? LeftyText(s) : s; }

// A Quest control's name with the face buttons turned round: A <-> X, B <-> Y (left-handed only). Only for control
// names ("A", "X + Y together", "B / Y"): a single capital letter standing alone.
const char *LeftyBtn(const char *s) {
    if (!XrLefty() || !s) return s;
    char *o = tl_ring[tl_at];
    int n = 0;
    bool any = false;
    for (const char *p = s; *p && n < 191; ++p) {
        char c = *p;
        const bool alone = (p == s || !(Al(p[-1]) || Dg(p[-1]))) && !(Al(p[1]) || Dg(p[1]));
        if (alone && (c == 'A' || c == 'B' || c == 'X' || c == 'Y')) c = c == 'A' ? 'X' : c == 'X' ? 'A' : c == 'B' ? 'Y' : 'B', any = true;
        o[n++] = c;
    }
    if (!any) return s;
    o[n] = 0, tl_at = (tl_at + 1) & 7;
    return o;
}

// ImGui's text, as it is measured and drawn (imgui_draw.cpp): the range is replaced by the turned text when it changes.
extern "C" void LeftyImFilter(const char **b, const char **e) {
    if (!XrLefty() || g_leftyTextHold || *e - *b < 4 || *e - *b > 8000) return;
    const int n = Swap(*b, *e, tl_im, sizeof tl_im);
    if (n < 0) return;
    *b = tl_im, *e = tl_im + n;
}

// mroom1: the prompts file's language, from its name ("bdvr-prompts-Italian.txt"; "bdvr-prompts.txt" = English)
int LeftyLang(const wchar_t *file) {
    static const wchar_t *const kName[kLangs] = {L"english", L"french", L"german", L"italian", L"polish", L"russian", L"spanish"};
    const wchar_t *d = file ? wcsrchr(file, L'-') : nullptr;
    if (!d) return kEn;
    ++d;
    for (int i = 1; i < kLangs; ++i) {
        const int l = (int)wcslen(kName[i]);
        if (WStarts(d, l, kName[i]) && d[l] == L'.') return i;
    }
    return kEn;
}

// mroom1: a training prompt's words (a whole VR: text or a button name from bdvr-prompts*.txt) turned for the real hands, in
// the file's language. Markup (<font ...>, <img .../>), [tokens] and line breaks ("\n" typed, or real) are copied as they are and
// split the text into pieces. Returns the new length in out (no terminator), or -1 when nothing changes (or right-handed).
int LeftyPromptSwap(int lang, const wchar_t *s, int n, wchar_t *out, int cap) {
    if (!XrLefty() || !s || n <= 0) return -1;
    if (lang < 0 || lang >= kLangs) lang = kEn;
    static thread_local wchar_t piece[8192];
    int o = 0;
    bool any = false;
    for (int i = 0; i < n;) {
        int j = i, skip = 0;  // the next piece is s[i..j); then skip characters copied as they are
        for (; j < n; ++j) {
            if (s[j] == L'<') {
                int k = j + 1;
                while (k < n && s[k] != L'>' && k - j < 400) ++k;
                if (k < n && s[k] == L'>') { skip = k + 1 - j; break; }
            } else if (s[j] == L'[') {
                int k = j + 1;
                while (k < n && (WAl(s[k]) || WDg(s[k]) || s[k] == L'_') && k - j < 48) ++k;
                if (k < n && s[k] == L']' && k > j + 1) { skip = k + 1 - j; break; }
            } else if (s[j] == L'\\' && j + 1 < n && s[j + 1] == L'n') { skip = 2; break; }
            else if (s[j] == L'\n' || s[j] == L'\r') { skip = 1; break; }
        }
        if (j > i) {
            const int k = lang == kEn ? ESwap(s, i, j, piece, 8192) : WSwap(kLang[lang], s, i, j, piece, 8192);
            const wchar_t *src = k >= 0 ? piece : s + i;
            const int sn = k >= 0 ? k : j - i;
            if (o + sn > cap) return -1;
            wmemcpy(out + o, src, sn), o += sn;
            any |= k >= 0;
        }
        if (o + skip > cap) return -1;
        wmemcpy(out + o, s + j, skip), o += skip;
        i = j + skip;
    }
    return any ? o : -1;
}
