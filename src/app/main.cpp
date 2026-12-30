#include "platform.h"
#include "ui/panel.h"
#include "devices/history.h"
#include <objbase.h>

namespace deck {
namespace {
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr UINT iconEvent = WM_APP + 10;
constexpr UINT_PTR resumeTimer = 1, jobTimer = 2;
constexpr int cmdOpen = 1, cmdExit = 2;
HANDLE checkJob{};
UINT taskbarCreated{};

wstring runCommand() {
    return L"\"" + executable() + L"\" --tray";
}

HANDLE start(const wstring& file, const wstring& args, bool elevated, HWND owner, int mode) {
    SHELLEXECUTEINFOW s{sizeof(s)};
    s.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    s.lpVerb = elevated ? L"runas" : L"open";
    s.lpFile = file.c_str();
    s.lpParameters = args.c_str();
    s.hwnd = owner;
    s.nShow = mode;
    return ShellExecuteExW(&s) ? s.hProcess : nullptr;
}

bool trayIcon(HWND hwnd, DWORD op, const wchar_t* status = nullptr) {
    NOTIFYICONDATAW icon{sizeof(icon)};
    icon.hWnd = hwnd;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    icon.uCallbackMessage = iconEvent;
    icon.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    wcscpy_s(icon.szTip, L"BravoDeck");
    if (status) {
        icon.uFlags |= NIF_INFO;
        wcscpy_s(icon.szInfoTitle, L"BravoDeck");
        wcscpy_s(icon.szInfo, status);
    }
    return Shell_NotifyIconW(op, &icon) != FALSE;
}

void show(bool setup) {
    auto panel = FindWindowW(panelClass, nullptr);
    if (panel) {
        ShowWindow(panel, SW_RESTORE);
        SetForegroundWindow(panel);
        if (setup)
            PostMessageW(panel, showSetup, 0, 0);
    } else {
        // Keep shell extensions and Core Audio out of the idle tray process.
        auto file = executable();
        auto command = L"\"" + file + (setup ? L"\" --setup-panel" : L"\" --panel");
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si,
                           &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }
}

void schedule(HWND hwnd) {
    if (number(settings, L"AutoRecover"))
        SetTimer(hwnd, resumeTimer, 8000, nullptr);
}

LRESULT CALLBACK resident(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == taskbarCreated && msg) {
        trayIcon(hwnd, NIM_ADD);
        return 0;
    }
    switch (msg) {
    case showPanel:
    case showSetup:
        show(msg == showSetup);
        return 0;
    case jobFinished:
        if (!lp && wp == playbackStalled)
            trayIcon(hwnd, NIM_MODIFY, L"播放仍停滞，请打开「诊断与恢复」检查设备。");
        else
            trayIcon(hwnd, NIM_MODIFY, lp ? (wp ? L"设备恢复失败，记录未保存。" : L"输出端点已就绪，记录未保存。")
                                         : wp ? L"后台操作未完成，请打开面板检查设备。" : L"后台操作已完成。");
        return 0;
    case iconEvent:
        if (lp == WM_LBUTTONUP)
            show(false);
        if (lp == WM_RBUTTONUP) {
            POINT p{};
            GetCursorPos(&p);
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, cmdOpen, L"打开 BravoDeck");
            AppendMenuW(menu, MF_STRING, cmdExit, L"退出");
            SetForegroundWindow(hwnd);
            auto choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hwnd, nullptr);
            DestroyMenu(menu);
            if (choice == cmdOpen)
                show(false);
            if (choice == cmdExit)
                PostMessageW(hwnd, closeDeck, 0, 0);
        }
        return 0;
    case WM_POWERBROADCAST:
        // RESUMESUSPEND can follow the same wake much later, when the user returns.
        if (wp == PBT_APMRESUMEAUTOMATIC)
            schedule(hwnd);
        return TRUE;
    case WM_TIMER:
        if (wp == resumeTimer) {
            KillTimer(hwnd, resumeTimer);
            if (!checkJob && number(settings, L"AutoRecover")) {
                checkJob = launch(L"--check");
                if (checkJob)
                    SetTimer(hwnd, jobTimer, 700, nullptr);
            }
        } else if (wp == jobTimer && checkJob && WaitForSingleObject(checkJob, 0) == WAIT_OBJECT_0) {
            KillTimer(hwnd, jobTimer);
            DWORD code{};
            GetExitCodeProcess(checkJob, &code);
            CloseHandle(checkJob);
            checkJob = nullptr;
            if (code == playbackStalled)
                trayIcon(hwnd, NIM_MODIFY, L"SK02 播放停滞。请暂停播放并调低耳放，在「诊断与恢复」中重置 USB 端口。");
            else if (code == ERROR_SUCCESS_REBOOT_REQUIRED)
                trayIcon(hwnd, NIM_MODIFY, L"音频接口未即时重启（3010）。请检查「诊断与恢复」。");
            else if (code == historyWriteFailed)
                trayIcon(hwnd, NIM_MODIFY, L"输出端点已就绪，但未能保存恢复记录。");
            else if (code == recoveryAndHistoryFailed)
                trayIcon(hwnd, NIM_MODIFY, L"设备恢复失败，未能保存恢复记录。");
            else if (code)
                trayIcon(hwnd, NIM_MODIFY, L"设备恢复未完成，请打开面板查看。");
        }
        return 0;
    case closeDeck:
    case WM_CLOSE:
        if (auto panel = FindWindowW(panelClass, nullptr))
            PostMessageW(panel, WM_CLOSE, 0, 0);
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (checkJob)
            CloseHandle(checkJob);
        trayIcon(hwnd, NIM_DELETE);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int runTray(HINSTANCE instance, const wstring& mode) {
    auto lock = CreateMutexW(nullptr, TRUE, L"Local\\BravoDeck.Tray");
    if (!lock)
        return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (mode != L"--tray") {
            for (int attempt = 0; attempt < 20; ++attempt) {
                if (auto window = FindWindowW(trayClass, nullptr)) {
                    DWORD pid{};
                    GetWindowThreadProcessId(window, &pid);
                    AllowSetForegroundWindow(pid);
                    PostMessageW(window, mode == L"--setup" ? showSetup : showPanel, 0, 0);
                    break;
                }
                Sleep(50);
            }
        }
        CloseHandle(lock);
        return 0;
    }
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpszClassName = trayClass;
    wc.lpfnWndProc = resident;
    RegisterClassW(&wc);
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    HWND hwnd = CreateWindowW(trayClass, L"BravoDeck Tray", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance,
                              nullptr);
    if (!hwnd)
        return 1;
    trayIcon(hwnd, NIM_ADD);
    if (mode == L"--tray")
        schedule(hwnd);
    else
        show(mode == L"--setup");
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
        DispatchMessageW(&msg);
    CloseHandle(lock);
    return 0;
}
} // namespace

bool autoStart() {
    return readString(HKEY_CURRENT_USER, runKey, L"BravoDeck") == runCommand();
}

bool setAutoStart(bool on) {
    if (on)
        return save(L"BravoDeck", runCommand(), runKey);
    return !autoStart() || RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, L"BravoDeck") == ERROR_SUCCESS;
}

HANDLE launch(const wstring& args, bool elevated, HWND owner) {
    return start(executable(), args, elevated, owner, SW_SHOWNORMAL);
}

HANDLE setupDriver(bool offline, HWND owner) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (!res)
        return nullptr;
    auto data = static_cast<const char*>(LockResource(LoadResource(nullptr, res)));
    if (!data)
        return nullptr;
    wstring args = L"-NoProfile -NonInteractive -STA -Command \"";
    args += offline ? L"$offline=$true\n" : L"$offline=$false\n";
    args.append(data, data + SizeofResource(nullptr, res));
    args += L"\"";
    wchar_t sys[MAX_PATH]{};
    GetSystemDirectoryW(sys, MAX_PATH);
    return start(wstring(sys) + L"\\WindowsPowerShell\\v1.0\\powershell.exe", args, false, owner, SW_HIDE);
}

void openSound() {
    ShellExecuteW(nullptr, L"open", L"ms-settings:sound", nullptr, nullptr, SW_SHOWNORMAL);
}

void openVendor() {
    ShellExecuteW(nullptr, L"open", L"https://support.fosiaudio.com/products/sk02", nullptr, nullptr,
                  SW_SHOWNORMAL);
}

int entry(HINSTANCE instance, int argc, LPWSTR* argv) {
    wstring mode = argc >= 2 ? argv[1] : L"";
    if (mode == L"--first-run")
        mode = readAsio().installed ? L"" : L"--setup";
    if (mode == L"--export-panel" && argc == 3)
        return exportPanel(argv[2]);
    if (mode == L"--panel" || mode == L"--setup-panel")
        return runPanel(mode == L"--setup-panel");
    if (mode == L"--check")
        return checkAfterResume();
    if (argc == 3 && (mode == L"--restart" || mode == L"--cycle" || mode == L"--auto-restart")) {
        if (mode == L"--auto-restart")
            return recover(argv[2], RecoveryMode::automatic);
        return recover(argv[2], mode == L"--cycle" ? RecoveryMode::cycle : RecoveryMode::restart);
    }
    if (mode == L"--exit") {
        if (auto window = FindWindowW(trayClass, nullptr))
            PostMessageW(window, closeDeck, 0, 0);
        return 0;
    }
    return runTray(instance, mode);
}
} // namespace deck

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int argc{};
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return 1;
    const bool tray = argc < 2 || !wcscmp(argv[1], L"--tray") || !wcscmp(argv[1], L"--setup") ||
                      !wcscmp(argv[1], L"--first-run");
    auto hr = tray ? E_FAIL : CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int code = deck::entry(instance, argc, argv);
    LocalFree(argv);
    if (SUCCEEDED(hr))
        CoUninitialize();
    return code;
}
