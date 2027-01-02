#include "platform.h"
#include "tray.h"
#include "shortcuts.h"
#include "update.h"
#include "ui/panel.h"
#include "devices/history.h"
#include <objbase.h>

namespace deck {
namespace {
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr UINT iconEvent = WM_APP + 10;
constexpr UINT_PTR resumeTimer = 1, jobTimer = 2;
constexpr UINT_PTR dailyTimer = 3, updateTimer = 4, cleanTimer = 5;
HANDLE updateJob{};
bool requestedUpdate{};
DWORD available{};
HANDLE installerJob{};
bool fetching{};
DWORD lastAttempt{};
ULONGLONG updateStarted{};
constexpr UINT cacheSnapshot = WM_APP + 11;
constexpr int cmdOpen = 1, cmdExit = 2, cmdMini = 3;
HANDLE checkJob{}, menuJob{};
UINT taskbarCreated{};
wstring cachedTip;
Shortcuts shortcuts;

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
    wcsncpy_s(icon.szTip, cachedTip.empty() ? L"BravoDeck" : cachedTip.c_str(), _TRUNCATE);
    if (status) {
        icon.uFlags |= NIF_INFO;
        wcscpy_s(icon.szInfoTitle, L"BravoDeck");
        wcscpy_s(icon.szInfo, status);
    }
    return Shell_NotifyIconW(op, &icon) != FALSE;
}

HANDLE startChild(PCWSTR args) {
    auto file = executable();
    auto command = L"\"" + file + L"\" " + args;
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
        return nullptr;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

void show(UINT request) {
    auto panel = FindWindowW(panelClass, nullptr);
    if (panel) {
        ShowWindow(panel, SW_RESTORE);
        SetForegroundWindow(panel);
        if (request != showPanel)
            PostMessageW(panel, request, 0, 0);
    } else {
        wstring args = request == showSetup ? L"--setup-panel" : request == showMini ? L"--mini-panel" :
                       request == showFull ? L"--full-panel" : L"--panel";
        if (sceneRequest(request))
            args = L"--scene-panel " + std::to_wstring(request - showScene);
        if (auto process = startChild(args.c_str()))
            CloseHandle(process);
    }
}

void cacheMenu(HWND hwnd, Format format) {
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t stamp[40]{};
    swprintf_s(stamp, L"BravoDeck   ·   缓存 %02u:%02u\n", time.wHour, time.wMinute);
    cachedTip = stamp + sharedLabel(format) + L"\n" + presetLabel(readAsio());
    trayIcon(hwnd, NIM_MODIFY);
}

DWORD WINAPI queryFormat(void*) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        return 0;
    auto device = selectDevice(devices(), preferred());
    auto fmt = device.ready() ? sharedOutputFormat(device.id) : Format{};
    CoUninitialize();
    return packFormat(fmt);
}

// Menu activation loads shell and input-method components. Keep them and Core
// Audio out of the resident process, even after the first context-menu click.
int runMenu() {
    auto tray = FindWindowW(trayClass, nullptr);
    if (!tray)
        return 1;
    POINT point{};
    GetCursorPos(&point);
    auto worker = CreateThread(nullptr, 0, queryFormat, nullptr, 0, nullptr);
    HWND owner = CreateWindowW(L"STATIC", L"BravoDeck Menu", WS_POPUP, point.x, point.y, 1, 1,
                               nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    DWORD code{};
    if (worker) {
        if (WaitForSingleObject(worker, 600) == WAIT_OBJECT_0)
            GetExitCodeThread(worker, &code);
        CloseHandle(worker);
    }
    if (!owner || !IsWindow(tray))
        return 1;
    PostMessageW(tray, cacheSnapshot, code, GetCurrentProcessId());
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return 1;
    const auto output = sharedLabel(unpackFormat(code));
    const auto preset = presetLabel(readAsio());
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, output.c_str());
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, preset.c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, cmdOpen, L"完整面板");
    AppendMenuW(menu, MF_STRING, cmdMini, L"Mini Deck");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, cmdExit, L"退出");
    SetForegroundWindow(owner);
    const auto choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, owner, nullptr);
    DestroyMenu(menu);
    DestroyWindow(owner);
    if (choice && IsWindow(tray)) {
        DWORD pid{};
        GetWindowThreadProcessId(tray, &pid);
        AllowSetForegroundWindow(pid);
        PostMessageW(tray, choice == cmdOpen ? showFull : choice == cmdMini ? showMini : closeDeck, 0, 0);
    }
    return 0;
}

void startMenu(HWND hwnd) {
    if (menuJob) {
        if (WaitForSingleObject(menuJob, 0) == WAIT_TIMEOUT)
            return;
        CloseHandle(menuJob);
    }
    menuJob = startChild(L"--tray-menu");
    if (menuJob)
        AllowSetForegroundWindow(GetProcessId(menuJob));
    else
        trayIcon(hwnd, NIM_MODIFY, L"无法打开托盘菜单。");
}

DWORD utcSeconds() {
    FILETIME t{};
    GetSystemTimeAsFileTime(&t);
    return DWORD((((ULONGLONG(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 10000000) - 11644473600ULL);
}

void scheduleUpdate(HWND hwnd) {
    KillTimer(hwnd, dailyTimer);
    if (!number(settings, updates::preference))
        return;
    const auto delay = updates::remaining(utcSeconds(), lastAttempt ? lastAttempt : number(settings, updates::lastCheck));
    SetTimer(hwnd, dailyTimer, (delay ? delay : 30) * 1000, nullptr);
}

void updateProgress(HWND hwnd, updates::State state) {
    if (auto panel = FindWindowW(panelClass, nullptr))
        PostMessageW(panel, updates::progress, available, LPARAM(state));
    if (state == updates::State::downloadFailed)
        trayIcon(hwnd, NIM_MODIFY, L"更新未打开。请在设置中重试，或前往 GitHub 发布页。");
}

void fetchUpdate(HWND hwnd, bool automatic) {
    if (!available || updateJob || installerJob)
        return;
    const auto args = (automatic ? L"--auto-update " : L"--fetch-update ") + updates::label(available);
    KillTimer(hwnd, cleanTimer);
    if (SetTimer(hwnd, updateTimer, 300, nullptr))
        updateJob = startChild(args.c_str());
    fetching = updateJob != nullptr;
    if (!fetching)
        KillTimer(hwnd, updateTimer);
    updateProgress(hwnd, fetching ? updates::State::downloading : updates::State::downloadFailed);
}

void deliverUpdate(HWND hwnd, DWORD code) {
    available = updates::valid(code) && code > updates::current ? code : 0;
    if (requestedUpdate) {
        if (auto panel = FindWindowW(panelClass, nullptr))
            PostMessageW(panel, updates::result, code, 0);
    } else if (available && number(settings, updates::preference)) {
        fetchUpdate(hwnd, true);
    }
    requestedUpdate = false;
}

void requestUpdate(HWND hwnd, bool manual) {
    if (!manual && !number(settings, updates::preference))
        return;
    if (fetching || installerJob) {
        if (manual)
            updateProgress(hwnd, fetching ? updates::State::downloading : updates::State::opened);
        else
            scheduleUpdate(hwnd);
        return;
    }
    requestedUpdate |= manual;
    if (updateJob)
        return;
    DWORD now = utcSeconds();
    lastAttempt = now;
    // Store only the attempt time. A failed connection must not turn a
    // restart or repeated resume into a burst of automatic requests.
    if (number(settings, updates::preference)) {
        RegSetKeyValueW(HKEY_CURRENT_USER, settings, updates::lastCheck, REG_DWORD, &now, sizeof(now));
        SetTimer(hwnd, dailyTimer, updates::day * 1000, nullptr);
    }
    updateStarted = GetTickCount64();
    if (SetTimer(hwnd, updateTimer, 200, nullptr))
        updateJob = startChild(L"--query-release");
    if (!updateJob) {
        KillTimer(hwnd, updateTimer);
        deliverUpdate(hwnd, 0);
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
    case updates::request:
        requestUpdate(hwnd, true);
        return 0;
    case updates::fetch:
        if (wp && wp == available && !updateJob && !installerJob)
            fetchUpdate(hwnd, false);
        else if (auto panel = FindWindowW(panelClass, nullptr))
            PostMessageW(panel, updates::progress, wp, LPARAM(updates::State::downloadFailed));
        return 0;
    case updates::reschedule:
        scheduleUpdate(hwnd);
        return 0;
    case reloadShortcut:
        return wp < slotCount && shortcuts.sync(hwnd, int(wp));
    case WM_HOTKEY:
        if (const int slot = shortcuts.find(wp); slot >= 0)
            show(showScene + slot);
        return 0;
    case showPanel:
    case showSetup:
    case showMini:
    case showFull:
        show(msg);
        return 0;
    case cacheSnapshot:
        if (menuJob && GetProcessId(menuJob) == DWORD(lp))
            cacheMenu(hwnd, unpackFormat(DWORD(wp)));
        return 0;
    case jobFinished:
        if (wp == playbackUnverified)
            trayIcon(hwnd, NIM_MODIFY, lp ? L"设备已连接，播放时钟待复查。记录未保存。" :
                                           L"设备已连接，请在「诊断与恢复」中复查播放时钟。");
        else if (!lp && wp == playbackStalled)
            trayIcon(hwnd, NIM_MODIFY, L"播放仍停滞，请打开「诊断与恢复」检查设备。");
        else
            trayIcon(hwnd, NIM_MODIFY, lp ? (wp ? L"设备恢复失败，记录未保存。" : L"输出设备已就绪，记录未保存。")
                                         : wp ? L"后台操作未完成，请打开面板检查设备。" : L"后台操作已完成。");
        return 0;
    case iconEvent:
        if (lp == WM_LBUTTONUP)
            show(showPanel);
        else if (lp == WM_RBUTTONUP)
            startMenu(hwnd);
        return 0;
    case WM_POWERBROADCAST:
        // RESUMESUSPEND can follow the same wake much later, when the user returns.
        if (wp == PBT_APMRESUMEAUTOMATIC) {
            schedule(hwnd);
            scheduleUpdate(hwnd);
        }
        return TRUE;
    case WM_TIMER:
        if (wp == cleanTimer) {
            KillTimer(hwnd, cleanTimer);
            updates::cleanPending();
        } else if (wp == updateTimer && installerJob) {
            if (WaitForSingleObject(installerJob, 0) == WAIT_TIMEOUT)
                return 0;
            CloseHandle(installerJob);
            installerJob = nullptr;
            KillTimer(hwnd, updateTimer);
            if (!updates::cleanPending())
                SetTimer(hwnd, cleanTimer, 8000, nullptr);
            updateProgress(hwnd, updates::State::done);
        } else if (wp == dailyTimer) {
            KillTimer(hwnd, dailyTimer);
            requestUpdate(hwnd, false);
        } else if (wp == updateTimer && updateJob) {
            DWORD code{};
            auto state = WaitForSingleObject(updateJob, 0);
            if (state == WAIT_TIMEOUT && (fetching || GetTickCount64() - updateStarted < 20000))
                return 0;
            if (state == WAIT_OBJECT_0)
                GetExitCodeProcess(updateJob, &code);
            CloseHandle(updateJob);
            updateJob = nullptr;
            KillTimer(hwnd, updateTimer);
            if (fetching) {
                fetching = false;
                if (code)
                    installerJob = OpenProcess(SYNCHRONIZE, FALSE, code);
                if (installerJob && SetTimer(hwnd, updateTimer, 1500, nullptr)) {
                    updateProgress(hwnd, updates::State::opened);
                } else {
                    if (installerJob)
                        CloseHandle(installerJob);
                    installerJob = nullptr;
                    SetTimer(hwnd, cleanTimer, 8000, nullptr);
                    updateProgress(hwnd, code ? updates::State::done : updates::State::downloadFailed);
                }
            } else
                deliverUpdate(hwnd, code);
        } else if (wp == resumeTimer) {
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
                trayIcon(hwnd, NIM_MODIFY, L"SK02 播放停滞。请暂停播放并调低耳放音量，在「诊断与恢复」中重置 USB 端口。");
            else if (code == playbackUnverified || code == unverifiedAndHistoryFailed)
                trayIcon(hwnd, NIM_MODIFY, code == playbackUnverified ?
                         L"设备已连接，请在「诊断与恢复」中复查播放时钟。" :
                         L"设备已连接，播放时钟待复查。记录未保存。");
            else if (code == ERROR_SUCCESS_REBOOT_REQUIRED)
                trayIcon(hwnd, NIM_MODIFY, L"请重启 Windows 完成设备恢复（3010）。");
            else if (code == historyWriteFailed)
                trayIcon(hwnd, NIM_MODIFY, L"输出设备已就绪，但未能保存恢复记录。");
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
        shortcuts.close(hwnd);
        if (updateJob)
            CloseHandle(updateJob);
        if (installerJob)
            CloseHandle(installerJob);
        if (menuJob)
            CloseHandle(menuJob);
        if (checkJob)
            CloseHandle(checkJob);
        trayIcon(hwnd, NIM_DELETE);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int runTray(HINSTANCE instance, const wstring& mode) {
    const UINT request = mode == L"--setup" ? showSetup : mode == L"--mini" ? showMini : showPanel;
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
                    PostMessageW(window, request, 0, 0);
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
    scheduleUpdate(hwnd);
    if (!updates::cleanPending())
        SetTimer(hwnd, cleanTimer, 8000, nullptr);
    for (int slot = 0; slot < slotCount; ++slot)
        if (!shortcuts.sync(hwnd, slot))
            trayIcon(hwnd, NIM_MODIFY, L"场景快捷键被占用，请在场景页重新分配。");
    if (mode == L"--tray")
        schedule(hwnd);
    else
        show(request);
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
    if (mode == L"--tray-menu")
        return runMenu();
    if (mode == L"--query-release")
        return int(updates::query());
    if ((mode == L"--auto-update" || mode == L"--fetch-update") && argc == 3)
        return int(updates::download(updates::version(argv[2]), mode == L"--auto-update"));
    if (mode == L"--scene-panel" && argc == 3 && wcslen(argv[2]) == 1 &&
        argv[2][0] >= L'0' && argv[2][0] < L'0' + slotCount)
        return runPanel(showScene + (argv[2][0] - L'0'));
    if (mode == L"--mini-panel" || mode == L"--full-panel")
        return runPanel(mode == L"--mini-panel" ? showMini : showFull);
    if (mode == L"--panel" || mode == L"--setup-panel")
        return runPanel(mode == L"--setup-panel" ? showSetup : showPanel);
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
                      !wcscmp(argv[1], L"--first-run") || !wcscmp(argv[1], L"--mini") ||
                      !wcscmp(argv[1], L"--tray-menu") || !wcscmp(argv[1], L"--query-release");
    auto hr = tray ? E_FAIL : CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int code = deck::entry(instance, argc, argv);
    LocalFree(argv);
    if (SUCCEEDED(hr))
        CoUninitialize();
    return code;
}
