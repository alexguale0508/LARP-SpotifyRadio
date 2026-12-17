// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace folder_radio {
// Only selectors and eligible physical touchpads need the fast cadence.
// Radial-only input remains sampled by the outer game loop.
constexpr bool fastTrackSampling(bool selectorOpen,bool nativeTouchEligible) {
    return selectorOpen||nativeTouchEligible;
}
// One action per neutral-to-pressed cycle. No auto-repeat, no deferred
// action after focus/menu/receiver loss, and no ambiguous simultaneous keys.
class RadialKeyEdge {
    bool armed=false;
public:
    unsigned sample(unsigned active,bool eligible) {
        if(!eligible){armed=false;return 0;}
        if(!active){armed=true;return 0;}
        if(!armed)return 0;
        armed=false;
        return (active&(active-1))==0?active:0;
    }
};
}
