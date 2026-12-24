// VERO Launcher Background Updater Agent (VeroUpdater.exe)
// Waits for VeroLauncher.exe to exit, atomically replaces the executable or runs
// a silent Inno Setup upgrade, and relaunches the updated VeroLauncher.exe.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>

static std::wstring getArg(const std::vector<std::wstring>& args, const std::wstring& key) {
    for (size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == key) return args[i + 1];
    }
    return L"";
}

static bool hasFlag(const std::vector<std::wstring>& args, const std::wstring& key) {
    for (const auto& a : args) if (a == key) return true;
    return false;
}

static bool endsWithI(const std::wstring& s, const std::wstring& suf) {
    if (s.size() < suf.size()) return false;
    return _wcsicmp(s.c_str() + (s.size() - suf.size()), suf.c_str()) == 0;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    if (argv) LocalFree(argv);

    std::wstring pidStr = getArg(args, L"--pid");
    std::wstring source = getArg(args, L"--source");
    std::wstring target = getArg(args, L"--target");
    bool relaunch = hasFlag(args, L"--relaunch");

    if (source.empty() || target.empty()) return 1;

    // 1. Wait for parent VeroLauncher.exe process to terminate cleanly
    if (!pidStr.empty()) {
        DWORD pid = static_cast<DWORD>(_wtoi(pidStr.c_str()));
        if (pid != 0) {
            HANDLE hProc = OpenProcess(SYNCHRONIZE, FALSE, pid);
            if (hProc) {
                WaitForSingleObject(hProc, 30000);
                CloseHandle(hProc);
            }
        }
    }
    Sleep(450);

    // 2. If source is an Inno Setup installer (*Setup*.exe), run it silently
    bool isSetup = (source.find(L"Setup") != std::wstring::npos || source.find(L"setup") != std::wstring::npos)
                   && endsWithI(source, L".exe");
    bool ok = false;

    if (isSetup) {
        std::wstring cmd = L"\"" + source + L"\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        std::vector<wchar_t> buf(cmd.begin(), cmd.end());
        buf.push_back(L'\0');
        if (CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            WaitForSingleObject(pi.hProcess, 180000);
            DWORD ec = 1;
            GetExitCodeProcess(pi.hProcess, &ec);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            ok = (ec == 0);
        }
    } else {
        // Atomic binary replacement with backup & retry loop (handles AV file locks)
        std::wstring backup = target + L".bak";
        DeleteFileW(backup.c_str());
        for (int attempt = 0; attempt < 20; ++attempt) {
            MoveFileExW(target.c_str(), backup.c_str(), MOVEFILE_REPLACE_EXISTING);
            if (CopyFileW(source.c_str(), target.c_str(), FALSE)) {
                ok = true;
                DeleteFileW(backup.c_str());
                break;
            }
            // Rollback if copy failed
            if (GetFileAttributesW(backup.c_str()) != INVALID_FILE_ATTRIBUTES) {
                MoveFileExW(backup.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);
            }
            Sleep(350);
        }
    }

    if (ok) {
        DeleteFileW(source.c_str());
    }

    // 3. Relaunch updated VeroLauncher.exe
    if (relaunch && GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) {
        std::wstring workDir = target;
        size_t pos = workDir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) workDir.resize(pos);
        ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, workDir.c_str(), SW_SHOWNORMAL);
    }

    return ok ? 0 : 2;
}
