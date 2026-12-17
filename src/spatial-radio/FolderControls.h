#pragma once
#include <Xinput.h>
#include "FolderBridge.h"
#include "RadialKeys.h"

namespace folder_radio {
inline constexpr DWORD selectorInputInterval = 12; // Shorter sampling only inside the active radio selector.

inline void publishDesktopCommand(volatile LONG& word, unsigned pressed) {
    LONG previous = InterlockedCompareExchange(&word, 0, 0);
    for (;;) {
        const auto serial = (static_cast<uint32_t>(previous) >> 7) + 1;
        const auto next = static_cast<LONG>((serial << 7) | (pressed & 7));
        const LONG observed = InterlockedCompareExchange(&word, next, previous);
        if (observed == previous) return;
        previous = observed;
    }
}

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
        radialEnabled = setting(L"SteamRadialKeys",1,1)!=0;
        constexpr const wchar_t* radialNames[]{L"RadialPlayPauseKey",L"RadialNextKey",L"RadialPreviousKey",L"RadialVolumeUpKey",L"RadialVolumeDownKey"};
        constexpr UINT radialDefaults[]{VK_NUMPAD2,VK_NUMPAD3,VK_NUMPAD1,VK_MULTIPLY,VK_DIVIDE};
        for(size_t i=0;i<radialKeys.size();++i) radialKeys[i]=setting(radialNames[i],radialDefaults[i],254);
        // Ambiguous duplicates are disabled instead of issuing multiple actions.
        const auto configured=radialKeys;
        for(size_t i=0;i<configured.size();++i)for(size_t j=0;j<configured.size();++j)
            if(i!=j&&configured[i]&&configured[i]==configured[j])radialKeys[i]=0;
        radioNextPad = setting(L"RadioNextPad", buttons[1] ? buttons[1] : XINPUT_GAMEPAD_B, 65535);
        radioPreviousPad = setting(L"RadioPreviousPad", buttons[2] ? buttons[2] : XINPUT_GAMEPAD_X, 65535);
    }

    bool isEnabled() const { return enabled; }
    bool radialKeysEnabled()const{return enabled&&radialEnabled;}
    // Use one foreground snapshot per input sample. Callers still perform
    // live receiver/focus checks before dispatching a game-thread command.
    static bool hasFocus(DWORD pid) { return foreground(pid); }
    unsigned pollRadial(DWORD pid,bool eligible){
        return pollRadialFocused(eligible&&radialKeysEnabled()&&foreground(pid));
    }
    unsigned pollRadialFocused(bool eligible){
        if(!radialKeysEnabled()||!eligible)return radialEdge.sample(0,false);
        unsigned active=0;
        for(size_t i=0;i<radialKeys.size();++i)if(down(radialKeys[i]))active|=1u<<i;
        return radialEdge.sample(active,true);
    }

    unsigned pollLegacy(DWORD pid, bool selected) {
        return pollLegacyFocused(enabled&&foreground(pid),selected);
    }
    unsigned pollLegacyFocused(bool focused,bool selected) {
        if (!enabled || !focused) { ready = false; return 0; }
        const bool chord = down(VK_CONTROL) && down(VK_MENU);
        const WORD rawPad = modifier ? currentPad() : 0;
        const WORD pad = held(rawPad, modifier) ? rawPad : 0;
        unsigned active = 0;
        for (size_t i : {0u, 3u, 4u})
            if ((chord && down(keys[i])) || held(pad, buttons[i])) active |= 1u << i;
        const auto pressed = selected && ready ? active & ~previous : 0;
        previous = active;
        ready = true;
        return pressed;
    }

    unsigned pollTrack(DWORD pid, bool selectorOpen, bool padSampled=false, WORD sampledPad=0) {
        return pollTrackFocused(selectorOpen&&enabled&&foreground(pid),padSampled,sampledPad);
    }
    unsigned pollTrackFocused(bool selectorFocused, bool padSampled=false, WORD sampledPad=0) {
        if (!enabled || !selectorFocused) {
            selectorReady = false;
            return 0;
        }
        const WORD pad = radioNextPad || radioPreviousPad ? (padSampled ? sampledPad : currentPad()) : 0;
        unsigned track = 0;
        if (down(keys[1]) || held(pad, radioNextPad)) track |= 2;
        if (down(keys[2]) || held(pad, radioPreviousPad)) track |= 4;
        const auto pressed = selectorReady ? track & ~previousTrack : 0;
        previousTrack = track;
        selectorReady = true;
        return pressed;
    }

private:
    static bool foreground(DWORD pid) {
        DWORD owner = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &owner);
        return owner == pid;
    }

    static bool down(UINT key) { return key && (GetAsyncKeyState(static_cast<int>(key)) & 0x8000); }
    static bool held(WORD state, UINT binding) { return binding && (state & binding) == binding; }

    static WORD currentPad() {
        XINPUT_STATE state{};
        for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot)
            if (XInputGetState(slot, &state) == ERROR_SUCCESS) return state.Gamepad.wButtons;
        return 0;
    }

    std::array<UINT, 5> keys{}, buttons{},radialKeys{};
    RadialKeyEdge radialEdge;
    bool radialEnabled=false;
    UINT modifier = 0, radioNextPad = 0, radioPreviousPad = 0;
    unsigned previous = 0, previousTrack = 0;
    bool enabled = false, ready = false, selectorReady = false;
};
}
