// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "SonyTouch.h"
#include <cmath>

namespace controller_track {
inline bool valvePadSelected(unsigned mode,unsigned pad) {
    return pad<2 && (mode==2 || mode==pad);
}
// SDL reports normalized coordinates. Convert into the shared Sony gesture
// units so the same horizontal distance, vertical limit and timing apply.
inline bool valveTouchPoint(TouchSample& sample,unsigned id,float x,float y) {
    if(!std::isfinite(x)||!std::isfinite(y)||x<0||x>1||y<0||y>1)return false;
    ++sample.count;
    sample.id=id;
    sample.x=static_cast<int>(x*1919.0f+0.5f);
    sample.y=static_cast<int>(y*1079.0f+0.5f);
    return true;
}
class ValveTouchPair {
    SwipeGesture gesture[2]{};
public:
    void reset(){for(auto& g:gesture)g.reset();}
    int sample(unsigned mode,const TouchSample (&pads)[2],const bool (&valid)[2],uint64_t now){
        // Reject simultaneous contacts across both selected pads, even if
        // each SDL pad exposes just one finger. Unselected pad is untouched.
        if(mode==2&&valid[0]&&valid[1]&&pads[0].count&&pads[1].count){
            reset();return 0;
        }
        int result=0;unsigned commands=0;
        for(unsigned i=0;i<2;++i){
            if(!valvePadSelected(mode,i)||!valid[i]){gesture[i].reset();continue;}
            const int dir=gesture[i].sample(pads[i],now);
            if(dir){result=dir;++commands;}
        }
        if(commands>1){reset();return 0;}
        return result;
    }
};
}
