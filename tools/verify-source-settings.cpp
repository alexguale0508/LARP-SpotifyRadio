// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include "../src/spatial-radio/SpatialSettings.h"
int main() {
    using Mode=AudioSource::Mode;
    using spotify_radio::RadioVolumeSetting;
    wchar_t dir[MAX_PATH]{}, ini[MAX_PATH]{};
    const DWORD n=GetTempPathW(MAX_PATH,dir);
    assert(n&&n<MAX_PATH&&GetTempFileNameW(dir,L"srp",0,ini));
    auto put=[&](const wchar_t* section,const wchar_t* key,const wchar_t* value){
        assert(WritePrivateProfileStringW(section,key,value,ini));
    };
    auto equal=[](float a,float b){return std::abs(a-b)<0.00001f;};
    put(L"Spatial",L"RadioVolume",L"0.42");
    put(L"YTMDesktop",L"MasterVolume",L"135");
    RadioVolumeSetting spotify(Mode::Spotify),youtube(Mode::YTMusicDesktop),
        local(Mode::Folder),apple(Mode::AppleMusic);
    assert(equal(spotify.read(ini),.42f)&&equal(local.read(ini),.42f)&&equal(apple.read(ini),.42f));
    assert(equal(youtube.read(ini),1.35f));
    put(L"Spotify",L"MasterVolume",L"180");
    put(L"LocalMusic",L"MasterVolume",L"125");
    put(L"AppleMusic",L"MasterVolume",L"210");
    assert(equal(spotify.read(ini),1.8f)&&equal(local.read(ini),1.25f)&&equal(apple.read(ini),2.f));
    assert(equal(youtube.read(ini),1.35f));
    std::atomic<float> volume{spotify.read(ini)};
    spotify.adjust(ini,.05f,volume);
    assert(equal(volume.load(),1.85f)&&equal(spotify.read(ini),1.85f));
    assert(equal(local.read(ini),1.25f)&&equal(youtube.read(ini),1.35f));
    put(L"Source",L"Mode",L"applemusic");
    auto source=AudioSource::load(ini);
    assert(source.mode==Mode::AppleMusic&&source.isDesktopSource());
    assert(source.matches(LR"(C:\Program Files\WindowsApps\AppleInc.AppleMusicWin_1.0.0.0_x64__nzyj5cx40ttqa\AppleMusic.exe)"));
    assert(!source.matches(LR"(C:\Other\AppleMusic.exe)"));
    assert(!source.matches(LR"(C:\Other\AppleInc.AppleMusicWin_1.0.0.0_x64__wrong\AppleMusic.exe)"));
    assert(DeleteFileW(ini));
    std::puts("Source settings: independent gain, legacy fallback, clamp and Apple package path PASS.");
}
