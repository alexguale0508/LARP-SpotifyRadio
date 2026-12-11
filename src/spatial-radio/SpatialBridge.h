#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "SpatialMix.h"

struct SpatialBridge {
    volatile LONG64 tick;
    volatile LONG64 stereo;
    volatile LONG mode;
    volatile LONG paused; // Previously padding, zero with an older adapter.
};
static_assert(sizeof(SpatialBridge) == 24 && offsetof(SpatialBridge, paused) == 20);

inline constexpr LONG cabinMode = 1;
inline constexpr LONG receiverOffMode = 8;
inline constexpr LONG selectedMode = 16;
inline constexpr LONG radioSelectorMode = 32;
inline constexpr LONG viseCabinMode = 64;
inline constexpr ULONGLONG spatialSampleMaxAge = 400;
inline constexpr ULONGLONG viseCabinSampleMaxAge = 2500;

inline void setSpatialPause(SpatialBridge& bridge, LONG status) {
    // If the native signal is temporarily unavailable, retain the last confirmed state.
    if (status == 1 || status == 2) InterlockedExchange(&bridge.paused, status == 2 ? 1 : 0);
}

inline bool spatialPaused(SpatialBridge& bridge) {
    return InterlockedCompareExchange(&bridge.paused, 0, 0) != 0;
}

inline void publishSpatial(SpatialBridge& bridge, spotify_radio::StereoGain gain, bool cabin, bool dialogue, bool cinematic,
                           bool receiverOff, bool selected, bool radioSelector = false, bool viseCabin = false) {
    LONG64 bits = 0;
    static_assert(sizeof(bits) == sizeof(gain));
    std::memcpy(&bits, &gain, sizeof(bits));
    InterlockedExchange64(&bridge.stereo, bits);
    InterlockedExchange(&bridge.mode, (cabin ? cabinMode : 0) | (dialogue ? 2 : 0) | (cinematic ? 4 : 0) |
                        (receiverOff ? receiverOffMode : 0) | (selected ? selectedMode : 0) |
                        (radioSelector ? radioSelectorMode : 0) | (viseCabin ? viseCabinMode : 0));
    InterlockedExchange64(&bridge.tick, static_cast<LONG64>(GetTickCount64()));
}

inline spotify_radio::StereoGain currentSpatial(SpatialBridge& bridge, ULONGLONG now = GetTickCount64()) {
    const auto tick = static_cast<ULONGLONG>(InterlockedCompareExchange64(&bridge.tick, 0, 0));
    if (!tick) return {};
    // Default time is sampled before reading the bridge. A concurrent publication can be newer.
    const auto age = now >= tick ? now - tick : 0;
    if (age > spatialSampleMaxAge) {
        const auto mode = InterlockedCompareExchange(&bridge.mode, 0, 0);
        constexpr LONG retainedCabin = viseCabinMode | cabinMode | selectedMode;
        if (age > viseCabinSampleMaxAge || (mode & (retainedCabin | receiverOffMode)) != retainedCabin ||
            spatialPaused(bridge)) return {};
    }
    const LONG64 bits = InterlockedCompareExchange64(&bridge.stereo, 0, 0);
    spotify_radio::StereoGain gain{};
    std::memcpy(&gain, &bits, sizeof(bits));
    return gain;
}
