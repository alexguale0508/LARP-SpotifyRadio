#pragma once
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cwchar>
#include <string>
#include "AudioSource.h"
#include "ModuleDirectory.h"

namespace spotify_radio {
inline float profileNumber(const wchar_t* file, const wchar_t* section, const wchar_t* key,
                           float fallback, float min, float max) {
    wchar_t raw[64]{};
    GetPrivateProfileStringW(section, key, L"", raw, ARRAYSIZE(raw), file);
    wchar_t* end = nullptr;
    const float parsed = std::wcstof(raw, &end);
    if (end == raw || !std::isfinite(parsed)) return fallback;
    while (*end == L' ' || *end == L'\t') ++end;
    return *end && *end != L';' ? fallback : std::clamp(parsed, min, max);
}

struct RadioVolumeSetting {
    explicit RadioVolumeSetting(AudioSource::Mode mode) : source(mode) {}

    float read(const wchar_t* ini) const {
        // Keep existing YTMDesktop percent settings and migrate other sources
        // lazily: their previous shared linear gain remains the fallback.
        const float fallback = source == AudioSource::Mode::YTMusicDesktop ? 100.0f :
            100.0f * profileNumber(ini,L"Spatial",L"RadioVolume",1.0f,0.0f,1.0f);
        return profileNumber(ini,AudioSource::preferences(source),L"MasterVolume",fallback,0.0f,200.0f)/100.0f;
    }
    void adjust(const wchar_t* ini, float change, std::atomic<float>& volume) const {
        const float previous = volume.load(std::memory_order_relaxed);
        const float next = std::clamp(previous + change, 0.0f, 2.0f);
        if (next == previous) return;
        wchar_t value[16]{};
        swprintf_s(value,L"%.0f",next*100.0f);
        if (WritePrivateProfileStringW(AudioSource::preferences(source),L"MasterVolume",value,ini))
            volume.store(read(ini),std::memory_order_relaxed);
    }
private:
    AudioSource::Mode source;
};

struct SpatialSettings {
    float interior = 0.65f, exterior = 0.55f, range = 35.0f, cutoff = 2300.0f;
    float radioVolume = 1.0f, dialogue = 0.48f, cinematic = 0.35f;
    float targetRms = 0.126f, fadeMs = 170.0f;

    static SpatialSettings load(const wchar_t* file, AudioSource::Mode source) {
        SpatialSettings settings;
        const auto value = [&](const wchar_t* key, float fallback, float min, float max) {
            return profileNumber(file, L"Spatial", key, fallback, min, max);
        };
        settings.interior = value(L"InteriorVolume", settings.interior, 0, 2);
        settings.exterior = value(L"ExteriorVolume", settings.exterior, 0, 2);
        settings.range = value(L"MaxDistance", settings.range, 3, 150);
        settings.cutoff = value(L"ExteriorCutoffHz", settings.cutoff, 300, 20000);
        settings.radioVolume = RadioVolumeSetting(source).read(file);
        settings.dialogue = value(L"DialogueVolume", settings.dialogue, 0, 1);
        settings.cinematic = value(L"CinematicVolume", settings.cinematic, 0, 1);
        settings.targetRms = value(L"TargetRms", settings.targetRms, 0, 0.25f);
        settings.fadeMs = value(L"TransitionMs", settings.fadeMs, 30, 1500);
        return settings;
    }

    static SpatialSettings load(HMODULE module = nullptr) {
        const auto directory = moduleDirectory(module);
        if (directory.empty()) return {};
        const auto file = directory + L"SpotifyRadio.ini";
        return load(file.c_str(), AudioSource::load(file.c_str()).mode);
    }
};
}
