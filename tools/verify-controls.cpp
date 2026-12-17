#include <windows.h>
#include <Xinput.h>
#include <array>
#include <string>
#include <cassert>
#include <cstdio>

static DWORD focus = 1;
static std::array<SHORT, 256> keys{};
static WORD buttons = 0;
static DWORD connectedSlot = 0;
static DWORD mockFocus(HWND, DWORD* pid) { *pid = focus; return 1; }
static HWND mockWindow() { return nullptr; }
static SHORT mockKey(int key) { return keys[key]; }
static DWORD mockPad(DWORD slot, XINPUT_STATE* state) {
    if (slot != connectedSlot) return ERROR_DEVICE_NOT_CONNECTED;
    state->Gamepad.wButtons = buttons;
    return ERROR_SUCCESS;
}
#define GetWindowThreadProcessId mockFocus
#define GetForegroundWindow mockWindow
#define GetAsyncKeyState mockKey
#define XInputGetState mockPad
#include "../src/spatial-radio/FolderControls.h"

int wmain(int argc, wchar_t** argv) {
    assert(argc == 3);
    folder_radio::ControlInput input(argv[1]);
    assert(input.isEnabled());
    auto poll = [&](bool open, bool selected = true) {
        return input.pollLegacy(1, selected) | input.pollTrack(1, open && selected);
    };
    assert(poll(false) == 0);
    for (const auto key : {'J', 'L'}) {
        const unsigned expected = key == 'J' ? 4 : 2;
        keys[key] = static_cast<SHORT>(0x8000);
        assert(poll(false) == 0);
        assert(poll(true) == 0); // already held when the selector appeared
        keys[key] = 0;
        assert(poll(true) == 0);
        keys[key] = static_cast<SHORT>(0x8000);
        assert(poll(true) == expected);
        assert(poll(true) == 0);
        assert(poll(false) == 0);
        assert(poll(true) == 0); // still held when reopening
        keys.fill(0);
        assert(poll(true) == 0);
    }
    constexpr WORD trackButtons[]{XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_B};
    for (const WORD button : trackButtons) {
        connectedSlot = 1;
        buttons = button;
        assert(poll(true, false) == 0); // another station
        assert(poll(true) == 0);
        buttons = 0;
        assert(poll(true) == 0);
        buttons = button;
        assert(poll(true) == (button == XINPUT_GAMEPAD_X ? 4u : 2u));
        assert(poll(true) == 0);
        focus = 2;
        assert(poll(true) == 0);
        focus = 1;
        assert(poll(true) == 0); // still held when focus returns
        buttons = 0;
        assert(poll(true) == 0);
        buttons = button;
        assert(poll(false) == 0); // fresh press after closing the selector
        assert(poll(true) == 0); // still held when reopened
        buttons = 0;
        assert(poll(true) == 0);
    }
    connectedSlot = 0;

    constexpr char commands[]{'K', 'U', 'M'};
    constexpr unsigned commandBits[]{1, 8, 16};
    for (unsigned i = 0; i < 3; ++i) {
        keys[commands[i]] = static_cast<SHORT>(0x8000);
        assert(poll(false) == 0);
        keys[VK_CONTROL] = keys[VK_MENU] = static_cast<SHORT>(0x8000);
        assert(poll(false) == commandBits[i]);
        assert(poll(false) == 0);
        keys.fill(0);
        assert(poll(false) == 0);
    }

    folder_radio::ControlInput custom(argv[2]);
    auto customPoll = [&](bool open) { return custom.pollLegacy(1, true) | custom.pollTrack(1, open); };
    assert(customPoll(true) == 0);
    keys['L'] = static_cast<SHORT>(0x8000);
    buttons = XINPUT_GAMEPAD_B;
    assert(customPoll(true) == 0); // replaced by G and Y
    keys.fill(0);
    buttons = XINPUT_GAMEPAD_X;
    keys['J'] = static_cast<SHORT>(0x8000);
    assert(customPoll(true) == 0); // both previous bindings disabled
    keys.fill(0);
    keys['G'] = static_cast<SHORT>(0x8000);
    assert(customPoll(true) == 2);
    keys.fill(0);
    buttons = 0;
    assert(customPoll(true) == 0);
    buttons = XINPUT_GAMEPAD_Y;
    assert(customPoll(true) == 2);
    buttons = XINPUT_GAMEPAD_A;
    assert(customPoll(false) == 0);
    buttons = XINPUT_GAMEPAD_RIGHT_SHOULDER | XINPUT_GAMEPAD_A;
    assert(customPoll(false) == 1); // configured play/pause still uses its modifier

    // One sampled focus state can be shared without changing hold semantics.
    folder_radio::ControlInput shared(argv[1]);
    assert(shared.pollTrackFocused(true,true,0)==0);
    keys.fill(0);
    assert(shared.pollTrackFocused(true,true,0)==0);
    keys['J']=static_cast<SHORT>(0x8000);
    assert(shared.pollTrackFocused(true,true,0)==4);
    assert(shared.pollTrackFocused(true,true,0)==0);
    assert(shared.pollTrackFocused(false,true,0)==0);
    assert(shared.pollTrackFocused(true,true,0)==0);
    keys.fill(0);
    assert(shared.pollRadialFocused(true)==0);
    keys[VK_NUMPAD3]=static_cast<SHORT>(0x8000);
    assert(shared.pollRadialFocused(true)==2);
    assert(shared.pollRadialFocused(true)==0);
    assert(shared.pollRadialFocused(false)==0);
    assert(shared.pollRadialFocused(true)==0);
    keys.fill(0);

    volatile LONG word = 0;
    folder_radio::publishDesktopCommand(word, 2);
    assert(word == (1 << 7 | 2));
    folder_radio::publishDesktopCommand(word, 1);
    assert(word == (2 << 7 | 1));
    folder_radio::publishDesktopCommand(word, 4);
    assert(word == (3 << 7 | 4));
    std::puts("Input PASS: direct J/L and X/B, custom/disabled bindings, holds, focus, station, selector and legacy playback controls.");
}
