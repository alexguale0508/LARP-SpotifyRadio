#pragma once
#include <Xinput.h>
#include "FolderBridge.h"

namespace folder_radio {
struct ControlInput {
    explicit ControlInput(const std::wstring& ini) {
        const auto setting = [&](const wchar_t* key, UINT fallback, UINT limit) {
            const UINT value = GetPrivateProfileIntW(L"Controls", key, fallback, ini.c_str());
            return value <= limit ? value : 0u;
        };
        constexpr const wchar_t* keyNames[]{L"PlayPauseKey", L"NextKey", L"PreviousKey", L"VolumeUpKey", L"VolumeDownKey"};
        constexpr const wchar_t* padNames[]{L"PlayPausePad", L"NextPad", L"PreviousPad", L"VolumeUpPad", L"VolumeDownPad"};
        constexpr UINT defaults[]{'K', 'L', 'J', 'U', 'M'};
        enabled = setting(L"Enabled", 1, 1) != 0;
        modifier = setting(L"PadModifier", 0, 65535);
        for (size_t i = 0; i < keys.size(); ++i) {
            keys[i] = setting(keyNames[i], defaults[i], 254);
            buttons[i] = setting(padNames[i], 0, 65535);
        }
    }

    bool isEnabled() const { return enabled; }

    unsigned poll(DWORD pid, bool selected) {
        if (!enabled) return 0;
        DWORD foreground = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
        if (foreground != pid) { ready = false; return 0; }

        const auto down = [](UINT key) { return key && (GetAsyncKeyState(static_cast<int>(key)) & 0x8000); };
        const bool chord = down(VK_CONTROL) && down(VK_MENU);
        XINPUT_STATE state{};
        WORD pad = 0;
        if (modifier && XInputGetState(0, &state) == ERROR_SUCCESS &&
            (state.Gamepad.wButtons & modifier) == modifier) pad = state.Gamepad.wButtons;

        unsigned active = 0;
        for (size_t i = 0; i < keys.size(); ++i) {
            if ((chord && down(keys[i])) || (buttons[i] && (pad & buttons[i]) == buttons[i])) active |= 1u << i;
        }
        const auto pressed = selected && ready ? active & ~previous : 0;
        previous = active;
        ready = true;
        return pressed;
    }

private:
    std::array<UINT, 5> keys{}, buttons{};
    UINT modifier = 0;
    unsigned previous = 0;
    bool enabled = false, ready = false;
};
}
