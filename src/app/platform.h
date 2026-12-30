#pragma once
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>

namespace deck {
using std::wstring;
constexpr wchar_t settings[] = L"Software\\BravoDeck";
constexpr wchar_t trayClass[] = L"BravoDeck.Resident";
constexpr wchar_t panelClass[] = L"BravoDeck.Panel";
constexpr UINT showPanel = WM_APP + 1;
constexpr UINT closeDeck = WM_APP + 2;
constexpr UINT showSetup = WM_APP + 3;
constexpr UINT jobFinished = WM_APP + 4;
constexpr UINT showMini = WM_APP + 5;
constexpr UINT showFull = WM_APP + 6;

inline wstring executable() {
    wchar_t path[32768];
    DWORD count = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    return wstring(path, count);
}

inline wstring readString(HKEY hive, const wchar_t* path, const wchar_t* key, DWORD flags = 0) {
    wchar_t value[1024]{};
    DWORD size = sizeof(value);
    if (RegGetValueW(hive, path, key, RRF_RT_REG_SZ | flags, nullptr, value, &size) != ERROR_SUCCESS)
        return {};
    return value;
}

inline DWORD number(const wchar_t* path, const wchar_t* key, DWORD fallback = 0) {
    DWORD value, size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, path, key, RRF_RT_REG_DWORD, nullptr, &value, &size) ==
                   ERROR_SUCCESS
               ? value
               : fallback;
}

inline bool save(const wchar_t* key, const wstring& value, const wchar_t* path = settings) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, path, key, REG_SZ, value.c_str(),
                           DWORD((value.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

inline bool toggle(const wchar_t* key, bool on) {
    DWORD value = on;
    return RegSetKeyValueW(HKEY_CURRENT_USER, settings, key, REG_DWORD, &value, sizeof(value)) ==
           ERROR_SUCCESS;
}

inline wstring preferred() {
    return readString(HKEY_CURRENT_USER, settings, L"Device");
}
bool autoStart();
bool setAutoStart(bool on);
HANDLE launch(const wstring& arguments, bool elevated = false, HWND owner = nullptr);
HANDLE setupDriver(bool offline, HWND owner);
void openSound();
void openVendor();
int runPanel(UINT request);
} // namespace deck
