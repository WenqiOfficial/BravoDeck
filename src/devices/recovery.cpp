#include "recovery.h"
#include "audio/endpoint.h"
#include "drivers/bravo.h"
#include <cfgmgr32.h>
#include <winioctl.h>
#include <initguid.h>
#include <devpkey.h>
#include <usbioctl.h>
#include <algorithm>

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
    if (nodeId(node).find(L"&MI_") != wstring::npos && CM_Get_Parent(&usb, node, 0) != CR_SUCCESS)
        return ERROR_NOT_FOUND;
    if (!nodeId(usb).starts_with(L"USB\\VID_") || CM_Get_Parent(&hub, usb, 0) != CR_SUCCESS)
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

bool unhealthy(const wstring& id) {
    for (const auto& item : devices()) {
        if (!sameDevice(item.id, id) || !item.statusKnown || item.problem == CM_PROB_DISABLED ||
            item.problem == CM_PROB_HARDWARE_DISABLED)
            continue;
        if (readAsio().state != 0)
            return false;
        const auto output = outputState(id);
        if (output == OutputState::unknown || output == OutputState::inactive)
            return false;
        return item.problem || !item.started || output == OutputState::missing;
    }
    return false;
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
        ULONG status{}, problem{};
        d.statusKnown = CM_Get_DevNode_Status(&status, &problem, node, 0) == CR_SUCCESS;
        if (d.statusKnown) {
            d.started = (status & DN_STARTED) != 0;
            if (status & DN_HAS_PROBLEM)
                d.problem = problem;
        }
        result.push_back(std::move(d));
    }
    return result;
}

Device selectDevice(const std::vector<Device>& available, const wstring& wanted) {
    if (wanted.empty())
        return available.size() == 1 ? available.front() : Device{};
    auto found = std::find_if(available.begin(), available.end(),
                              [&](const Device& d) { return sameDevice(d.id, wanted); });
    return found != available.end() ? *found : Device{};
}

int recover(const wstring& requested, bool cycle) {
    if (requested.empty() || requested.find(L'"') != wstring::npos)
        return ERROR_INVALID_PARAMETER;
    const auto id = selectDevice(devices(), requested).id;
    if (id.empty())
        return ERROR_NOT_FOUND;
    HANDLE lock = CreateMutexW(nullptr, TRUE, L"Local\\BravoDeck.Recovery");
    if (!lock || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (lock)
            CloseHandle(lock);
        return ERROR_BUSY;
    }
    DEVINST node{};
    auto target = id;
    int result = ERROR_NOT_FOUND;
    if (CM_Locate_DevNodeW(&node, target.data(), CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS && isAudio(node, id))
        result = cycle ? cyclePort(node) : restart(id);
    if (!result) {
        result = ERROR_NOT_READY;
        Sleep(1000);
        for (int i = 0; i < 20; ++i) {
            if (outputState(id) == OutputState::active) {
                result = ERROR_SUCCESS;
                break;
            }
            Sleep(500);
        }
    }
    ReleaseMutex(lock);
    CloseHandle(lock);
    return result;
}

int autoRestart(const wstring& id) {
    if (!number(settings, L"AutoRecover") || !sameDevice(preferred(), id) || !unhealthy(id))
        return 0;
    return recover(id, false);
}

int checkAfterResume() {
    auto id = preferred();
    if (id.empty() || !number(settings, L"AutoRecover") || !unhealthy(id))
        return 0;
    Sleep(4000);
    if (!number(settings, L"AutoRecover") || !sameDevice(preferred(), id) || !unhealthy(id))
        return 0;
    HANDLE job = launch(L"--auto-restart \"" + id + L"\"", true);
    if (!job)
        return int(GetLastError());
    DWORD code{};
    if (WaitForSingleObject(job, INFINITE) != WAIT_OBJECT_0 || !GetExitCodeProcess(job, &code))
        code = GetLastError();
    CloseHandle(job);
    return int(code);
}
} // namespace deck
