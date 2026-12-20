// The port's own texts (menus, options, key names, hints) in the game's languages. The game's pages exist once per language: each tells
// its language when it opens (port_menu.cpp, ceTrace("PORTL")), so what we say always follows the language the game itself uses.
#pragma once
#include <string>
enum { LANG_EN, LANG_FR, LANG_IT, LANG_DE, LANG_ES, LANG_NL, LANG_PT, LANG_DA, LANG_FI, LANG_NO, LANG_PL, LANG_SV, LANG_RU, LANG_JA, LANG_KO, LANG_ZH, LANG_COUNT };
int text_lang();                                                       // in use
void text_lang_set(int lang);
int text_lang_from(const std::string& path);                           // of a file in the game's archive
const char* tr(const char* english, int lang = -1);                    // UTF-8; -1: the language in use
std::wstring text_wide(const char* utf8);
std::string text_utf8(const std::wstring& wide);
const char* hint_for(const std::wstring& hint, bool keyboard, bool wheel = true);          // what to say (a text of tr) instead of a hint that speaks of the wireless controller, for mouse and keyboard or an Xbox controller; null: the hint is fine
std::wstring hint_text(const char* english, int lang = -1);             // the same with the game's marks for the pictures
int text_check();                                                       // tests
