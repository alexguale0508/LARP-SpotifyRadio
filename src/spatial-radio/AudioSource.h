#pragma once
#include <windows.h>
#include <string>
#include <iterator>

struct AudioSource {
    enum class Mode { Spotify, Folder, External, YTMusicDesktop, Disabled, AppleMusic };
    Mode mode = Mode::Spotify;
    std::wstring executable;

    static AudioSource load(const wchar_t* ini) {
        wchar_t mode[32]{};
        GetPrivateProfileStringW(L"Source", L"Mode", L"app", mode, ARRAYSIZE(mode), ini);
        if (!_wcsicmp(mode, L"app") || !_wcsicmp(mode, L"spotify")) return {};
        if (!_wcsicmp(mode, L"folder")) return {Mode::Folder, {}};
        if (!_wcsicmp(mode, L"ytmdesktop") || !_wcsicmp(mode, L"youtube-music-desktop"))
            return {Mode::YTMusicDesktop, {}};
        if (!_wcsicmp(mode, L"applemusic")) return {Mode::AppleMusic, {}};
        if (_wcsicmp(mode, L"external")) return {Mode::Disabled, {}};
        wchar_t path[32768]{};
        const DWORD size = GetPrivateProfileStringW(L"Source", L"ExecutablePath", L"", path, ARRAYSIZE(path), ini);
        if (size < 4 || size >= ARRAYSIZE(path) - 1 || path[1] != L':' || path[2] != L'\\')
            return {Mode::Disabled, {}};
        const auto* separator = wcsrchr(path, L'\\');
        const auto* name = separator ? separator + 1 : path;
        const DWORD attributes = GetFileAttributesW(path);
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return {Mode::Disabled, {}};
        for (const auto* allowed : {L"vlc.exe", L"AppleMusic.exe", L"TIDAL.exe", L"Deezer.exe"}) {
            if (!_wcsicmp(name, allowed))
                return {Mode::External, path};
        }
        return {Mode::Disabled, {}};
    }

    bool matches(const wchar_t* image) const {
        if (mode == Mode::External) return !_wcsicmp(image, executable.c_str());
        if (mode == Mode::AppleMusic) {
            // Store package paths contain a version; match the package family
            // and executable, not an arbitrary process with the same basename.
            std::wstring full(image);
            const auto slash=full.find_last_of(L'\\');
            if(slash==std::wstring::npos || _wcsicmp(full.c_str()+slash+1,L"AppleMusic.exe")) return false;
            const auto previous=full.find_last_of(L'\\',slash-1);
            const auto package=full.substr(previous==std::wstring::npos?0:previous+1,
                slash-(previous==std::wstring::npos?0:previous+1));
            constexpr wchar_t prefix[]=L"AppleInc.AppleMusicWin_";
            constexpr wchar_t suffix[]=L"_nzyj5cx40ttqa";
            return package.size()>std::size(prefix)+std::size(suffix)-2 &&
                !_wcsnicmp(package.c_str(),prefix,std::size(prefix)-1) &&
                !_wcsicmp(package.c_str()+package.size()-(std::size(suffix)-1),suffix);
        }
        if (mode == Mode::YTMusicDesktop) {
            const auto* slash = wcsrchr(image, L'\\');
            return slash && !_wcsicmp(slash + 1, L"youtube-music-desktop-app.exe");
        }
        if (mode != Mode::Spotify) return false;
        const auto* slash = wcsrchr(image, L'\\');
        return slash && !_wcsicmp(slash + 1, L"Spotify.exe");
    }

    const wchar_t* processName() const {
        return mode == Mode::AppleMusic ? L"AppleMusic.exe" :
            mode == Mode::YTMusicDesktop ? L"youtube-music-desktop-app.exe" : L"Spotify.exe";
    }

    static const wchar_t* preferences(Mode mode) {
        switch(mode) {
        case Mode::YTMusicDesktop: return L"YTMDesktop";
        case Mode::Folder: return L"LocalMusic";
        case Mode::AppleMusic: return L"AppleMusic";
        case Mode::External: return L"External";
        default: return L"Spotify";
        }
    }
    static const char* stationLabel(Mode mode) {
        switch(mode) {
        case Mode::YTMusicDesktop: return "YT Music Radio";
        case Mode::Folder: return "Local Music Radio";
        case Mode::AppleMusic: return "Apple Music Radio";
        default: return "Spotify Radio";
        }
    }
    bool isDesktopSource() const { return mode == Mode::Spotify || mode == Mode::YTMusicDesktop || mode == Mode::AppleMusic || mode == Mode::External; }
};
