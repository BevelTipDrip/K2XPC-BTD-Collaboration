// The port's texts in every language (runtime/src/port_text.cpp). test.exe HINTS.txt: the game's own hints, collected by hints.py from the player's archive.
// In each language the five that speak of the wireless controller have to be found, for mouse and keyboard and for an Xbox controller, and no other; with the mouse
// also the sniper's two (its zoom on the wheel, hold the mouse steady).
#include "../../runtime/src/port_text.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
void kz_log(const char* f, ...) { va_list v; va_start(v, f); vprintf(f, v); va_end(v); puts(""); }
int main(int argc, char** argv) {
    int bad = text_check(), cases = 0; const char* const want[2][7] = {
        { "Hold both {L} & {R} and turn the left stick anti-clockwise {CCW}", "{CW} Turn the left stick clockwise", "{CCW} Turn the left stick anti-clockwise", "Move the left analog stick", "Hold {L} & {R}", nullptr, nullptr },
        { "Hold both {L} & {R} and circle the mouse anti-clockwise {CCW}", "{CW} Circle the mouse clockwise", "{CCW} Circle the mouse anti-clockwise", "Tilt the mouse", "Hold {R}", "Scroll {W} to change zoom mode", "Hold the mouse steady for increased accuracy" } };
    std::map<int, std::map<std::string, int>> got[2]; std::ifstream f(argc > 1 ? argv[1] : ""); std::string line;
    while (std::getline(f, line)) {
        const size_t a = line.find('\t'), b = line.find('\t', a + 1); const int lang = atoi(line.c_str()); const std::string t = line.substr(b + 1);
        for (int kb = 0; kb < 2; kb++) if (const char* n = hint_for(text_wide(t.c_str()), kb)) { got[kb][lang][n]++; cases++; const std::wstring say = hint_text(n, lang); if (say.empty() || say.find(L'{') != say.npos) { printf("language %d: %s is not made right\n", lang, n); bad++; } if (argc > 2 && kb == atoi(argv[2])) printf("%2d  %s\n    -> %s\n", lang, t.substr(0, 120).c_str(), text_utf8(say).c_str()); }
    }
    for (int kb = 0; kb < 2; kb++) for (int l = 0; l < LANG_COUNT; l++) {
        for (const char* w : want[kb]) if (w && !got[kb][l][w]) { printf("language %d, %s: not found: %s\n", l, kb ? "keyboard" : "Xbox", w); bad++; }
        for (auto& [n, k] : got[kb][l]) { bool known = false; for (const char* w : want[kb]) known |= w && n == w; if (k && !known) { printf("language %d: %s should not be there\n", l, n.c_str()); bad++; } if (k > 2) printf("language %d: %d texts count as %s\n", l, k, n.c_str()); }
    }
    for (auto& [p, l] : { std::pair<const char*, int>{ "LocalCachePS3/lumps/English/cachedjspingamesp.core", LANG_EN }, { "LocalCachePS3/Lumps/Chinese_Traditional/CachedJspMainMenu.core", LANG_ZH }, { "Interface/SVO/SVML/no/kin/menu/mainmenu.jsp", LANG_NO }, { "Interface/SVO/SVML/zh-hk/kin/menu/mainmenu.jsp", LANG_ZH }, { "Interface/SVO/SVML/en-gb/kin/menu/mainmenu.jsp", LANG_EN }, { "Interface/SVO/SVML/ru/kin/menu/startscreen.jsp", LANG_RU } }) { cases++; if (text_lang_from(p) != l) { printf("%s: language %d\n", p, text_lang_from(p)); bad++; } }
    printf("%d cases, %d wrong\n", cases, bad); return bad != 0;
}
