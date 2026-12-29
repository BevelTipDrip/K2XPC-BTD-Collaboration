// The launcher's ONLINE pages (docs/ONLINE.md): the servers a player has added, invitations, the server on this PC with its players, friends, and the second player.
// launcher.cpp draws them and passes the keys, clicks and buttons on; everything about online play is in launcher_online.cpp, typing in launcher_entry.cpp.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <string>
#include "launcher.h"
#include "launcher_entry.h"

// Two players on one PC: K2XPC once more with --player 2, with settings, saves and a log of its own in userdata/player2 (main.cpp)
void launcher_args(int& argc, char** argv);        // takes out what is meant for these pages
std::filesystem::path launcher_user_folder();      // this player's

namespace online {
struct Host { void* window = nullptr; std::function<void(const wchar_t* choose)> refresh; std::function<void()> start, save; std::function<bool()> ready, held;
    std::function<std::filesystem::path(const std::wstring& title, const wchar_t* kinds)> pick; std::function<std::filesystem::path(const std::wstring& title, const std::filesystem::path& name)> place; std::function<void(const std::filesystem::path&)> show; std::function<void()> call, howto; }; // Linux; howto: HOW TO PLAY ONLINE, where no text file lies beside the program, where the launcher has them: a file to open, a place to save one, a folder or page of the web to show, a sound and a sign that somebody came
    // window: HWND; refresh: the buttons anew, with the one called `choose` chosen; start: the game; save: k2xpc.cfg; ready: the game can be started; held: a button of the page is being held, null: the launcher cannot tell
using Add = std::function<void(const std::wstring& label, std::function<void()> act)>;
using Row = std::function<void(const wchar_t* label, const std::wstring& text, uint32_t color)>;
using Say = std::function<void(const std::wstring& text, uint32_t color)>;

bool key(const std::string& k, const std::string& v); // an entry of k2xpc.cfg; false: not one of these pages'
void keys(std::ostream& f);
void load();                                       // once k2xpc.cfg was read
bool direct();                                     // --play: whether the game can start without the launcher's window; waits for the server when it is on this PC
LaunchChoice finish(LaunchChoice c);               // what was chosen, with this player's folder and the online settings (KZ_NET)

void attach(Host h);
void detach();                                     // the window is closing
bool open();                                       // one of these pages is shown, not the game's
int buttons(const Add& add, const std::wstring& keep); // theirs; the one to choose: that called `keep`, if it is still there; -1: the game's page has its own; -2: none, a key of the drawn keyboard is chosen
void main_buttons(const Add& add);                 // beside PLAY on the game's page
bool trouble();                                   // online play is on and its server cannot be reached: main_buttons has PLAY OFFLINE
void play();                                       // PLAY
bool back();                                       // Esc and B; false: on the game's page
const wchar_t* title();                            // of the page. Windows shows none, and only sees by it that the page is another
bool list();                                       // it has a list to go through (Linux)
const wchar_t* back_word();                        // what they do
bool steer(int dx, int dy);                        // arrows, first offered here: a list or the drawn keyboard; false: they are for the buttons
bool click(float x, float y, bool down);           // the same for the mouse
bool press(const std::wstring& label);             // the mouse went down on a button: true for one that is held (HOLD AND SPEAK), which has begun then
void drop(const std::filesystem::path& file);      // a file dropped on the window
bool paste();                                      // Ctrl+V; false: what was copied is no link, and a text is being typed
void focus();                                      // the window came to the front: a link may have been copied meanwhile
void follow();                                     // every tick
std::wstring key_of_page();                        // everything these pages show that can change
void texts(const Row& row, const Say& say, const entry::Cell& cell, float& y);
void main_texts(const Row& row, int stage);        // on the game's page. 0: something of the game is missing, so only what needs an answer; 1: nearly ready; 2: the game can start
}
