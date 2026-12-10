#pragma once
#include <windows.h>
#include <string>

inline std::wstring radioStopName(DWORD pid) {
    return L"Local\\SpotifyRadio-Stop-" + std::to_wstring(pid);
}

class RadioLifetime {
public:
    explicit RadioLifetime(DWORD pid)
        : game(OpenProcess(SYNCHRONIZE, FALSE, pid)),
          stop(OpenEventW(SYNCHRONIZE, FALSE, radioStopName(pid).c_str())) {}
    ~RadioLifetime() {
        if (stop) CloseHandle(stop);
        if (game) CloseHandle(game);
    }
    RadioLifetime(const RadioLifetime&) = delete;
    RadioLifetime& operator=(const RadioLifetime&) = delete;
    explicit operator bool() const { return game && stop; }
    bool alive(DWORD milliseconds = 0) const {
        if (!*this) return false;
        const HANDLE signals[]{game, stop};
        return WaitForMultipleObjects(2, signals, FALSE, milliseconds) == WAIT_TIMEOUT;
    }
private:
    HANDLE game, stop;
};
