// The player's disc as one file (.iso). Only read, never changed, and never decrypted: an image that is still encrypted is recognised and left alone.
#pragma once
#include <filesystem>
#include <string>
enum class IsoState { game, encrypted, incomplete, other }; // game: holds a PS3 game with a readable data_ps3.psarc; other: no PS3 game with such an archive, or no disc image
struct IsoLook { IsoState state = IsoState::other; std::string sfo; }; // sfo: the bytes of PS3_GAME/PARAM.SFO, which are readable on an encrypted disc too
IsoLook iso_look(const std::filesystem::path& iso);                              // reads the file itself, opens nothing in Windows: a few milliseconds
// Has Windows open the image as a disc without a drive letter and returns its root (the folder that holds PS3_GAME), empty with the reason in `why` when it cannot.
// It stays open until another one is opened, iso_close, or the end of this process, however that comes.
std::filesystem::path iso_open(const std::filesystem::path& iso, std::string& why);
void iso_close();
