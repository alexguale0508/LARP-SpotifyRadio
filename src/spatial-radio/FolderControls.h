#pragma once
#include <Xinput.h>
#include "FolderBridge.h"

namespace folder_radio {
inline constexpr DWORD selectorInputInterval = 12; // Shorter sampling only inside the active radio selector.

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
        radioNextPad = setting(L"RadioNextPad", buttons[1] ? buttons[1] : XINPUT_GAMEPAD_B, 65535);
        radioPreviousPad = setting(L"RadioPreviousPad", buttons[2] ? buttons[2] : XINPUT_GAMEPAD_X, 65535);
    }

    bool isEnabled() const { return enabled; }

    unsigned poll(DWORD pid, bool selected, bool selectorOpen) {
        if (!enabled) return 0;
        DWORD foreground = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
        if (foreground != pid) { ready = selectorReady = false; return 0; }

        const auto down = [](UINT key) { return key && (GetAsyncKeyState(static_cast<int>(key)) & 0x8000); };
        const bool chord = down(VK_CONTROL) && down(VK_MENU);
        const bool direct = selected && selectorOpen;
        XINPUT_STATE state{};
        WORD rawPad = 0;
        if (modifier || (direct && (radioNextPad || radioPreviousPad))) {
            for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot) {
                if (XInputGetState(slot, &state) != ERROR_SUCCESS) continue;
                rawPad = state.Gamepad.wButtons;
                break;
            }
        }
        const WORD pad = modifier && (rawPad & modifier) == modifier ? rawPad : 0;
        const auto held = [](WORD state, UINT binding) { return binding && (state & binding) == binding; };

        unsigned active = 0;
        for (size_t i : {0u, 3u, 4u})
            if ((chord && down(keys[i])) || held(pad, buttons[i])) active |= 1u << i;
        const auto pressed = selected && ready ? active & ~previous : 0;
        previous = active;
        ready = true;

        unsigned track = 0;
        if (direct) {
            if (down(keys[1]) || held(rawPad, radioNextPad)) track |= 2;
            if (down(keys[2]) || held(rawPad, radioPreviousPad)) track |= 4;
        }
        const auto trackPressed = direct && selectorReady ? track & ~previousTrack : 0;
        previousTrack = track;
        selectorReady = direct;
        return pressed | trackPressed;
    }

private:
    std::array<UINT, 5> keys{}, buttons{};
    UINT modifier = 0, radioNextPad = 0, radioPreviousPad = 0;
    unsigned previous = 0, previousTrack = 0;
    bool enabled = false, ready = false, selectorReady = false;
};
}
