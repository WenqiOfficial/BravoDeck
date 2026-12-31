#include "recovery_policy.h"
#include "history.h"
#include "drivers/bravo.h"
#include <cfgmgr32.h>
#include <winioctl.h>
#include <initguid.h>
#include <devpkey.h>
#include <usbioctl.h>

namespace deck {
namespace {
wstring property(DEVINST node, const DEVPROPKEY& key) {
    DEVPROPTYPE type{};
    wchar_t value[512]{};
    ULONG size = sizeof(value);
    if (CM_Get_DevNode_PropertyW(node, &key, &type, reinterpret_cast<BYTE*>(value), &size, 0) != CR_SUCCESS ||
        type != DEVPROP_TYPE_STRING)
        return {};
    return value;
}

bool matchesSk02Interface(const wstring& id) {
    constexpr wchar_t prefix[] = L"USB\\VID_262A&PID_0001&MI_01\\";
    return _wcsnicmp(id.c_str(), prefix, ARRAYSIZE(prefix) - 1) == 0;
}

bool isAudio(DEVINST node, const wstring& id, bool* bravoDriver = nullptr) {
    auto service = property(node, DEVPKEY_Device_Service);
    bool bravo = _wcsicmp(service.c_str(), L"BvoHdUAC") == 0 || _wcsicmp(service.c_str(), L"BvoFSUac") == 0;
    if (bravoDriver)
        *bravoDriver = bravo;
    return bravo || (_wcsicmp(service.c_str(), L"usbaudio2") == 0 && matchesSk02Interface(id));
}

wstring nodeId(DEVINST node) {
    wchar_t id[MAX_DEVICE_ID_LEN]{};
    return CM_Get_Device_IDW(node, id, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS ? id : L"";
}

int cyclePort(DEVINST node) {
    DEVINST usb = node, hub{};
    if (usbInterface(nodeId(node)) && CM_Get_Parent(&usb, node, 0) != CR_SUCCESS)
        return ERROR_NOT_FOUND;
    if (_wcsnicmp(nodeId(usb).c_str(), L"USB\\VID_", 8) != 0 || CM_Get_Parent(&hub, usb, 0) != CR_SUCCESS)
        return ERROR_NOT_FOUND;

    auto key = property(usb, DEVPKEY_Device_Driver);
    auto hubId = nodeId(hub);
    ULONG count{};
    if (key.empty() || hubId.empty() ||
        CM_Get_Device_Interface_List_SizeW(&count, const_cast<GUID*>(&GUID_DEVINTERFACE_USB_HUB),
                                           hubId.data(),
                                           CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS ||
        count < 2)
        return ERROR_NOT_FOUND;
    std::vector<wchar_t> links(count);
    if (CM_Get_Device_Interface_ListW(const_cast<GUID*>(&GUID_DEVINTERFACE_USB_HUB), hubId.data(),
                                      links.data(), count,
                                      CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS)
        return ERROR_NOT_FOUND;

    HANDLE handle = CreateFileW(links.data(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return int(GetLastError());

    // Match the live port's driver key, even if identical DACs share the hub.
    DWORD received{};
    int result = ERROR_NOT_FOUND;
    USB_NODE_INFORMATION hubInfo{};
    if (DeviceIoControl(handle, IOCTL_USB_GET_NODE_INFORMATION, &hubInfo, sizeof(hubInfo), &hubInfo,
                        sizeof(hubInfo), &received, nullptr)) {
        ULONG ports = hubInfo.u.HubInformation.HubDescriptor.bNumberOfPorts;
        for (ULONG index = 1; index <= ports; ++index) {
            alignas(USB_NODE_CONNECTION_DRIVERKEY_NAME) BYTE buffer[2048 + sizeof(wchar_t)]{};
            auto item = reinterpret_cast<USB_NODE_CONNECTION_DRIVERKEY_NAME*>(buffer);
            item->ConnectionIndex = index;
            if (!DeviceIoControl(handle, IOCTL_USB_GET_NODE_CONNECTION_DRIVERKEY_NAME, item, 2048, item, 2048,
                                 &received, nullptr) ||
                item->ActualLength > 2048 || received < sizeof(*item) ||
                _wcsicmp(item->DriverKeyName, key.c_str()))
                continue;
            USB_CYCLE_PORT_PARAMS params{index, 0};
            if (!DeviceIoControl(handle, IOCTL_USB_HUB_CYCLE_PORT, &params, sizeof(params), &params,
                                 sizeof(params), &received, nullptr))
                result = int(GetLastError());
            else
                result = params.StatusReturned ? ERROR_GEN_FAILURE : ERROR_SUCCESS;
            break;
        }
    } else
        result = int(GetLastError());
    CloseHandle(handle);
    return result;
}

int restart(const wstring& id) {
    wchar_t system[MAX_PATH]{};
    GetSystemDirectoryW(system, MAX_PATH);
    auto file = wstring(system) + L"\\pnputil.exe";
    auto cmd = L"\"" + file + L"\" /restart-device \"" + id + L"\"";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(file.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr,
                        &si, &pi))
        return int(GetLastError());
    CloseHandle(pi.hThread);
    // This worker owns the recovery mutex until pnputil really exits.
    DWORD code{};
    if (WaitForSingleObject(pi.hProcess, INFINITE) != WAIT_OBJECT_0 || !GetExitCodeProcess(pi.hProcess, &code))
        code = GetLastError();
    CloseHandle(pi.hProcess);
    return int(code);
}

bool needsRecovery(const Device& target) {
    return !target.id.empty() && number(settings, L"AutoRecover") && sameDevice(preferred(), target.id) &&
           shouldAutoRestart(target, outputState(target.id), readAsio().state, sessionsIdle);
}

void readStatus(DEVINST node, Device& device) {
    ULONG status{}, problem{};
    device.statusKnown = CM_Get_DevNode_Status(&status, &problem, node, 0) == CR_SUCCESS;
    device.started = device.statusKnown && (status & DN_STARTED);
    device.problem = device.statusKnown && (status & DN_HAS_PROBLEM) ? problem : 0;
}

bool recovered(const wstring& id) {
    // A restart may invalidate the previous DEVINST. Locate only this instance again.
    Device current;
    current.id = id;
    DEVINST node{};
    if (CM_Locate_DevNodeW(&node, current.id.data(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS ||
        !isAudio(node, id))
        return false;
    readStatus(node, current);
    return outputReady(current, outputState(id));
}
} // namespace

bool Device::isSk02() const {
    return matchesSk02Interface(id) &&
           (_wcsicmp(name.c_str(), L"Fosi Audio SK02") == 0 || _wcsicmp(name.c_str(), L"SK02") == 0);
}

std::vector<Device> devices() {
    constexpr ULONG flags = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    std::vector<Device> result;
    ULONG count{};
    if (CM_Get_Device_ID_List_SizeW(&count, L"USB", flags) != CR_SUCCESS || !count)
        return result;
    std::vector<wchar_t> list(count);
    if (CM_Get_Device_ID_ListW(L"USB", list.data(), count, flags) != CR_SUCCESS)
        return result;
    for (auto id = list.data(); *id; id += wcslen(id) + 1) {
        DEVINST node{};
        Device d;
        if (CM_Locate_DevNodeW(&node, id, CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS ||
            !isAudio(node, id, &d.bravoDriver))
            continue;
        d.id = id;
        d.name = property(node, DEVPKEY_Device_FriendlyName);
        d.version = property(node, DEVPKEY_Device_DriverVersion);
        if (d.name.empty())
            d.name = property(node, DEVPKEY_Device_DeviceDesc);
        readStatus(node, d);
        result.push_back(std::move(d));
    }
    return result;
}

int recover(const wstring& requested, RecoveryMode mode) {
    if (requested.empty() || requested.find(L'"') != wstring::npos)
        return ERROR_INVALID_PARAMETER;
    HANDLE lock = CreateMutexW(nullptr, TRUE, L"Local\\BravoDeck.Recovery");
    if (!lock)
        return int(GetLastError());
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(lock);
        return ERROR_BUSY;
    }
    // Re-read the live device and user preferences after UAC, with the recovery lock held.
    const auto device = selectDevice(devices(), requested);
    const auto& id = device.id;
    if (mode == RecoveryMode::automatic && !needsRecovery(device)) {
        ReleaseMutex(lock);
        CloseHandle(lock);
        return skippedRecovery;
    }
    DEVINST node{};
    auto target = id;
    int result = ERROR_NOT_FOUND;
    if (!id.empty() && CM_Locate_DevNodeW(&node, target.data(), CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS &&
        isAudio(node, id))
        result = mode == RecoveryMode::cycle ? cyclePort(node) : restart(id);
    if (!result) {
        result = ERROR_NOT_READY;
        Sleep(1000);
        for (int i = 0; i < 20; ++i) {
            if (recovered(id)) {
                result = ERROR_SUCCESS;
                break;
            }
            Sleep(500);
        }
    }
    // PnP can reappear with an active render endpoint while its queue still cannot drain.
    // Preserve the actual command error (notably 3010) if the restart was deferred.
    if (result == ERROR_SUCCESS && device.isSk02())
        result = checkedRecoveryResult(checkOutput(id, OutputProbe::silentPlayback));
    ReleaseMutex(lock);
    CloseHandle(lock);
    return result;
}

int checkAfterResume() {
    auto id = preferred();
    if (id.empty() || !number(settings, L"AutoRecover"))
        return 0;
    auto first = selectDevice(devices(), id);
    // A present SK02 can have a frozen USB render path after sleep. This is
    // a warning only. Never turn a silent probe into an automatic port reset.
    if (first.isSk02() && first.ready() && outputState(id) == OutputState::active) {
        auto stillSelected = [&] { return number(settings, L"AutoRecover") && sameDevice(preferred(), id); };
        auto initial = checkOutput(id, OutputProbe::silentPlayback);
        if (initial.progress.state != PlaybackState::stalled)
            return 0;
        Sleep(4000);
        auto next = selectDevice(devices(), id);
        if (!stillSelected() || !next.isSk02() || !next.ready())
            return 0;
        auto confirmed = checkOutput(id, OutputProbe::silentPlayback);
        return sameStalledOutput(initial, confirmed) && stillSelected() ? playbackStalled : 0;
    }
    if (!needsRecovery(first))
        return 0;
    Sleep(4000);
    if (!needsRecovery(selectDevice(devices(), id)))
        return 0;
    HANDLE job = launch(L"--auto-restart \"" + id + L"\"", true);
    if (!job)
        return int(GetLastError());
    DWORD code{};
    if (WaitForSingleObject(job, INFINITE) != WAIT_OBJECT_0 || !GetExitCodeProcess(job, &code))
        code = GetLastError();
    CloseHandle(job);
    if (code == skippedRecovery)
        return ERROR_SUCCESS;
    if (code != ERROR_BUSY && !recordRecovery(RecoveryMode::automatic, code)) {
        if (code == playbackUnverified)
            return unverifiedAndHistoryFailed;
        return code == ERROR_SUCCESS ? historyWriteFailed : recoveryAndHistoryFailed;
    }
    return int(code);
}
} // namespace deck
