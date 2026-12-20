// "K2XPC Skip Launcher.exe": starts K2XPC.exe next to it with --play, which checks the copy as the launcher does and, when
// everything is ready, starts the game without showing the launcher. When something is missing (no game, a build or the shaders
// still to make) the launcher opens and says what. It waits for the game, so that whatever started it sees it run.
#include <windows.h>
#include <string>
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    std::wstring self(32768, L'\0'); self.resize(GetModuleFileNameW(nullptr, self.data(), (DWORD)self.size()));
    const std::wstring dir = self.substr(0, self.find_last_of(L"\\/") + 1), exe = dir + L"K2XPC.exe"; std::wstring cmd = L"\"" + exe + L"\" --play";
    STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
        MessageBoxW(nullptr, (L"K2XPC.exe was not found next to this program:\n" + exe + L"\n\nKeep K2XPC Skip Launcher.exe in the K2XPC folder.").c_str(), L"K2XPC", MB_OK | MB_ICONERROR); return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE); DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return (int)code;
}
