#pragma once
#include <windows.h>
#include <string>

inline HANDLE claimRadioProcess() {
    const auto name = L"Local\\SpotifyRadio-Owner-" + std::to_wstring(GetCurrentProcessId());
    const HANDLE claim = CreateMutexW(nullptr, FALSE, name.c_str());
    if (claim && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(claim);
        return nullptr;
    }
    return claim;
}
