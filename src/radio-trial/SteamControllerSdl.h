// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <cstdint>
#include "ControllerTrackLogic.h"
#include "ValveTouch.h"

namespace controller_track {
// Observe only SDL3 already loaded and initialized by the host. Never load
// another SDL library, open/close host gamepads, pump events, change mappings,
// or write to the controller. No Steamworks DLL or SDK dependency.
class SteamControllerSdl {
    struct Gamepad;
    using Id=uint32_t;
    HMODULE module=nullptr;
    uint32_t (*wasInit)(uint32_t)=nullptr;
    void (*lock)()=nullptr;
    void (*unlock)()=nullptr;
    Id* (*gamepads)(int*)=nullptr;
    void (*freeList)(void*)=nullptr;
    Gamepad* (*fromId)(Id)=nullptr;
    bool (*connected)(Gamepad*)=nullptr;
    uint16_t (*vendor)(Gamepad*)=nullptr;
    const char* (*name)(Gamepad*)=nullptr;
    bool (*hasAxis)(Gamepad*,int)=nullptr;
    int16_t (*axis)(Gamepad*,int)=nullptr;
    bool (*button)(Gamepad*,int)=nullptr;
    int (*touchpads)(Gamepad*)=nullptr;
    int (*fingers)(Gamepad*,int)=nullptr;
    bool (*finger)(Gamepad*,int,int,bool*,float*,float*,float*)=nullptr;
    // SDL gamepad mapping names, not guessed raw indices.
    int (*buttonFromString)(const char*)=nullptr;
    bool (*hasButton)(Gamepad*,int)=nullptr;
    bool ready=false,touchReady=false;
    int padClick[2]{-1,-1}, genericClick=-1;
    uint64_t nextScan=0,nextResolve=0;
    struct Slot {
        Id id=0; bool present=false; unsigned left=0,right=0,buttons=0;
        int16_t sticks[4]{};
        ValveDevice kind=ValveDevice::None;
        int padCount=0;
        int fingerCount[2]{};
        int click[2]{-1,-1};
        ValveTouchPair swipe;
    };
    Slot slots[4]{};
    template<class Fn> bool resolve(Fn& fn,const char* exportName){
        fn=reinterpret_cast<Fn>(GetProcAddress(module,exportName));
        return fn!=nullptr;
    }
    bool bind(uint64_t now){
        if(ready)return true;
        if(now<nextResolve)return false;
        nextResolve=now+1000;
        // Retain the existing host module while calling its exports; no load
        // by filename/path and no change to SDL initialization state.
        if(!module&&!GetModuleHandleExW(0,L"SDL3.dll",&module))return false;
        ready=resolve(wasInit,"SDL_WasInit")&&resolve(lock,"SDL_LockJoysticks")&&
            resolve(unlock,"SDL_UnlockJoysticks")&&resolve(gamepads,"SDL_GetGamepads")&&
            resolve(freeList,"SDL_free")&&resolve(fromId,"SDL_GetGamepadFromID")&&
            resolve(connected,"SDL_GamepadConnected")&&resolve(vendor,"SDL_GetGamepadVendor")&&
            resolve(name,"SDL_GetGamepadName")&&resolve(hasAxis,"SDL_GamepadHasAxis")&&
            resolve(axis,"SDL_GetGamepadAxis")&&resolve(button,"SDL_GetGamepadButton");
        if(ready){
            touchReady=resolve(touchpads,"SDL_GetNumGamepadTouchpads")&&
                resolve(fingers,"SDL_GetNumGamepadTouchpadFingers")&&
                resolve(finger,"SDL_GetGamepadTouchpadFinger");
            resolve(buttonFromString,"SDL_GetGamepadButtonFromString");
            resolve(hasButton,"SDL_GamepadHasButton");
            if(buttonFromString&&hasButton){
                padClick[0]=buttonFromString("lefttouchpad");
                padClick[1]=buttonFromString("righttouchpad");
                genericClick=buttonFromString("touchpad");
            }
        }
        return ready;
    }
    bool recognized(Gamepad* pad)const{
        return pad&&connected(pad)&&valveController(vendor(pad),name(pad))&&hasAxis(pad,4)&&hasAxis(pad,5);
    }
    void touchCaps(Slot& slot,Gamepad* pad){
        slot.kind=valveDevice(vendor(pad),name(pad));
        slot.padCount=touchReady?touchpads(pad):0;
        // Require the two separate pad identities before assigning left/right.
        // SDL's native Valve drivers expose left=0 and right=1.
        if(slot.padCount!=2){slot.padCount=0;return;}
        for(int i=0;i<2;++i){
            slot.fingerCount[i]=fingers(pad,i);
            if(slot.fingerCount[i]<1||slot.fingerCount[i]>8)slot.fingerCount[i]=0;
            slot.click[i]=-1;
            if(buttonFromString&&hasButton){
                // Dedicated mappings where provided; a common click mapping
                // is conservatively treated as a click on either pad.
                const int specific=padClick[i];
                if(specific>=0&&hasButton(pad,specific))slot.click[i]=specific;
                else if(genericClick>=0&&hasButton(pad,genericClick))slot.click[i]=genericClick;
            }
        }
    }
    void discover(){
        int count=0;
        Id* ids=gamepads(&count);
        if(!ids)return;
        // Stable slots by SDL instance ID, not transient enumeration order.
        for(auto& slot:slots)if(slot.id){
            auto* pad=fromId(slot.id);
            if(!recognized(pad))slot={};
            else touchCaps(slot,pad);
        }
        for(int i=0;i<count&&i<128;++i){
            if(!ids[i])continue;
            bool known=false;
            for(const auto& slot:slots)if(slot.id==ids[i])known=true;
            if(known)continue; // already validated in the first pass
            Slot* vacant=nullptr;
            for(auto& slot:slots)if(!slot.id){vacant=&slot;break;}
            if(!vacant)break;
            auto* pad=fromId(ids[i]);
            if(!recognized(pad))continue;
            vacant->id=ids[i];touchCaps(*vacant,pad);
        }
        freeList(ids);
    }
public:
    struct Sample {Id id=0;bool present=false,active=false;unsigned left=0,right=0;};
    SteamControllerSdl()=default;
    SteamControllerSdl(const SteamControllerSdl&)=delete;
    SteamControllerSdl& operator=(const SteamControllerSdl&)=delete;
    ~SteamControllerSdl(){if(module)FreeLibrary(module);}
    void reset(){
        // Keep the discovered identities, but never treat the first sample
        // after loss of focus as activity or an already-armed trigger.
        for(auto& slot:slots)slot.present=false;
    }
    void resetTouch(){for(auto& slot:slots)slot.swipe.reset();}
    bool hasTouch(bool controllers,bool deck,unsigned mode)const{
        for(const auto& slot:slots)if(slot.id&&slot.padCount==2&&
            ((controllers&&slot.kind==ValveDevice::Controller)||(deck&&slot.kind==ValveDevice::Deck))){
            for(unsigned i=0;i<2;++i)if(valvePadSelected(mode,i)&&slot.fingerCount[i])return true;
        }
        return false;
    }
    int pollTouch(uint64_t now,bool allow,bool controllers,bool deck,unsigned mode){
        if(!allow||(!controllers&&!deck)||mode>2){resetTouch();return 0;}
        if(!bind(now)||!touchReady||!(wasInit(0x00002000u)&0x00002000u)){resetTouch();return 0;}
        if(now<nextScan&&!hasTouch(controllers,deck,mode))return 0;
        lock();
        struct Unlock {void (*fn)();~Unlock(){fn();}} guard{unlock};
        if(now>=nextScan){nextScan=now+1000;discover();}
        unsigned commands=0;int result=0;
        for(auto& slot:slots){
            if(!slot.id||slot.padCount!=2||
               !((controllers&&slot.kind==ValveDevice::Controller)||(deck&&slot.kind==ValveDevice::Deck))){
                slot.swipe.reset();continue;
            }
            Gamepad* pad=fromId(slot.id);
            if(!pad||!connected(pad)){slot={};continue;}
            TouchSample samples[2]{};
            bool valid[2]{};
            for(unsigned i=0;i<2;++i){
                if(!valvePadSelected(mode,i)||!slot.fingerCount[i])continue;
                valid[i]=true;
                samples[i].clicked=slot.click[i]>=0&&button(pad,slot.click[i]);
                for(int j=0;j<slot.fingerCount[i];++j){
                    bool down=false;float x=0,y=0;
                    if(!finger(pad,static_cast<int>(i),j,&down,&x,&y,nullptr)||
                       (down&&!valveTouchPoint(samples[i],static_cast<unsigned>(j),x,y))){
                        valid[i]=false;break;
                    }
                }
            }
            const int dir=slot.swipe.sample(mode,samples,valid,now);
            if(dir){result=dir;++commands;}
        }
        if(commands>1){resetTouch();return 0;}
        return result;
    }
    void poll(uint64_t now,Sample (&samples)[4]){
        if(!bind(now)||!(wasInit(0x00002000u)&0x00002000u)){reset();return;}
        // Skip taking SDL's lock on most polls when no Valve pad exists.
        bool any=false;
        for(const auto& slot:slots)if(slot.id)any=true;
        if(!any&&now<nextScan)return;
        lock();
        struct Unlock {void (*fn)();~Unlock(){fn();}} guard{unlock};
        if(now>=nextScan){nextScan=now+1000;discover();}
        for(unsigned i=0;i<4;++i){
            auto& slot=slots[i];
            if(!slot.id)continue;
            Gamepad* pad=fromId(slot.id);
            if(!pad||!connected(pad)){slot={};continue;}
            const unsigned left=sdlTrigger(axis(pad,4)),right=sdlTrigger(axis(pad,5));
            unsigned buttons=0;
            for(int j=0;j<15;++j)if(button(pad,j))buttons|=1u<<j;
            int16_t sticks[4]{};
            bool moved=false;
            for(int j=0;j<4;++j){
                sticks[j]=axis(pad,j);
                const int delta=int(sticks[j])-int(slot.sticks[j]);
                if(delta>4096||delta<-4096)moved=true;
            }
            const auto changed=[](unsigned a,unsigned b){return a>b?a-b>8:b-a>8;};
            samples[i]={slot.id,true,slot.present&&(moved||buttons!=slot.buttons||
                changed(left,slot.left)||changed(right,slot.right)),left,right};
            slot.present=true;slot.left=left;slot.right=right;slot.buttons=buttons;
            for(int j=0;j<4;++j)slot.sticks[j]=sticks[j];
        }
    }
};
}
