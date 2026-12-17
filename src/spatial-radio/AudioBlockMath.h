// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cmath>

namespace spotify_radio {
// The fade setting is immutable for a processor's lifetime. Cache the common
// packet size but recalculate for variable capture packets and short final blocks.
class BlockSmoothing {
public:
    void update(unsigned frames, float fadeMs) {
        if (valid && frames == previousFrames && fadeMs == previousFade) return;
        const float seconds = frames / 44100.0f;
        normalization = 1.0f - std::exp(-seconds / 4.0f);
        blend = 1.0f - std::exp(-seconds * 1000.0f / fadeMs);
        previousFrames = frames;
        previousFade = fadeMs;
        valid = true;
    }
    float normalization = 0;
    float blend = 0;
private:
    unsigned previousFrames = 0;
    float previousFade = 0;
    bool valid = false;
};
}
