// The player's folders by Windows' names (linux/src/winlite.cpp): from the desktop's own list, user-dirs.dirs
#pragma once
#include "windows.h"
typedef LONG HRESULT; typedef int KNOWNFOLDERID; enum : int { FOLDERID_LocalAppData, FOLDERID_Documents, FOLDERID_Desktop, FOLDERID_Downloads };
#define SUCCEEDED(r) ((r) >= 0)
HRESULT SHGetKnownFolderPath(KNOWNFOLDERID id, DWORD, HANDLE, wchar_t** p); inline void CoTaskMemFree(void* p) { free(p); }
