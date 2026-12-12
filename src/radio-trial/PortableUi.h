// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include "../spatial-radio/PersonalRadio.h"

namespace portable_ui {
inline std::atomic<bool> enabled{false};
inline std::atomic<spotify_radio::PortableStation> station{spotify_radio::PortableStation::Unknown};
inline std::atomic<spotify_radio::PowerPrompt> prompt{spotify_radio::PowerPrompt::Unknown};
inline std::atomic<unsigned> level{0};
inline std::atomic<bool> styleOff{false};
inline std::atomic<uint64_t> labelAt{0};
inline std::atomic<uint64_t> promptAt{0};

inline void reset() {
    station.store(spotify_radio::PortableStation::Unknown);
    prompt.store(spotify_radio::PowerPrompt::Unknown);
    level.store(0);
    styleOff.store(false);
    labelAt.store(0);
    promptAt.store(0);
}

inline void setEnabled(bool value) {
    if (enabled.exchange(value) && !value) reset();
}

inline void observeStation(spotify_radio::PortableStation kind, uint64_t now) {
    if (!enabled.load(std::memory_order_relaxed)) return;
    if (station.exchange(kind) != kind) {
        prompt.store(spotify_radio::PowerPrompt::Unknown);
        level.store(0);
        styleOff.store(false);
        promptAt.store(0);
    }
    labelAt.store(kind == spotify_radio::PortableStation::Ours ? now : 0);
}

inline void observeLayout(uint64_t now) {
    if (enabled.load(std::memory_order_relaxed) && station.load() == spotify_radio::PortableStation::Ours)
        labelAt.store(now);
}

inline void observeStyle(bool off) {
    if (enabled.load(std::memory_order_relaxed) && station.load() == spotify_radio::PortableStation::Ours)
        styleOff.store(off);
}

inline void observePrompt(const char* text, uint64_t now) {
    if (!enabled.load(std::memory_order_relaxed) || station.load() != spotify_radio::PortableStation::Ours) return;
    const auto value = spotify_radio::portablePrompt(text);
    if (value.power != spotify_radio::PowerPrompt::Unknown) {
        prompt.store(value.power);
        promptAt.store(now);
    }
    if (value.volume) level.store(value.volume);
}

inline spotify_radio::PortableHints current() {
    return {station.load(), prompt.load(), level.load(), styleOff.load(), labelAt.load(), promptAt.load()};
}
}
