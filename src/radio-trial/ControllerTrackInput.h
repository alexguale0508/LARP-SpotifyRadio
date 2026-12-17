// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <Xinput.h>
#include <mmsystem.h>
#include "ControllerTrackLogic.h"
#include "SteamControllerSdl.h"
namespace controller_track {
class Input {
    struct History {bool present=false;DWORD packet=0,buttons=0,x=0,y=0,z=0,r=0,u=0,v=0;};
    History lastX[4]{},lastS[16]{};
    DeviceProbe xboxProbe[4]{}, sonyProbe[16]{};
    bool sonyCaps[16]{}, buttonsOnly[16]{};
    unsigned sonyCount=0;
    uint64_t nextScan=0;
    TriggerLatch latch;
    TrackEdge edge;
    PadChoice choice;
    unsigned device=UINT32_MAX, held=0;
    WORD firstXboxButtons=0;
    SteamControllerSdl steam;
    uint32_t steamId=0;
    bool steamEnabled=true;
public:
    explicit Input(bool enableSteam=true):steamEnabled(enableSteam){}
    bool connected()const{return device!=UINT32_MAX;}
    bool steamActive()const{return device>=20&&device<24;}
    bool down()const{return held!=0;}
    WORD legacyPad()const{return firstXboxButtons;}
    void resetSteamTouch(){steam.resetTouch();}
    bool steamTouchAvailable(bool controllers,bool deck,unsigned mode)const{
        return steam.hasTouch(controllers,deck,mode);
    }
    int pollSteamTouch(uint64_t now,bool allow,bool controllers,bool deck,unsigned mode){
        return steam.pollTouch(now,allow,controllers,deck,mode);
    }
    int poll(uint64_t now,bool allow){
        if(!allow){edge.reset();latch.reset();held=0;firstXboxButtons=0;device=UINT32_MAX;choice.device=UINT32_MAX;steamId=0;steam.reset();return 0;}
        XINPUT_STATE xbox[4]{};JOYINFOEX sony[16]{};
        bool presentX[4]{},presentS[16]{};
        unsigned firstX=UINT32_MAX,firstS=UINT32_MAX,activeX=UINT32_MAX,activeS=UINT32_MAX;
        for(unsigned i=0;i<4;++i){
            auto& old=lastX[i];
            if(!xboxProbe[i].due(now)){old.present=false;continue;}
            presentX[i]=XInputGetState(i,&xbox[i])==ERROR_SUCCESS;
            xboxProbe[i].result(now,presentX[i]);
            if(!presentX[i]){old.present=false;continue;}
            if(firstX==UINT32_MAX)firstX=i;
            if(old.present&&old.packet!=xbox[i].dwPacketNumber)activeX=i;
            old.present=true;old.packet=xbox[i].dwPacketNumber;
        }
        firstXboxButtons=firstX<4?xbox[firstX].Gamepad.wButtons:0;
        if(now>=nextScan){
            nextScan=now+1000;
            const auto count=joyGetNumDevs();
            sonyCount=count<16?count:16;
            for(unsigned i=0;i<16;++i){JOYCAPSW caps{};
                const bool found=i<sonyCount&&joyGetDevCapsW(i,&caps,sizeof(caps))==JOYERR_NOERROR&&caps.wMid==0x054c;
                if(!found||!sonyCaps[i]){lastS[i].present=false;buttonsOnly[i]=false;sonyProbe[i]={};}
                sonyCaps[i]=found;
            }
        }
        for(unsigned i=0;i<sonyCount;++i){
            auto& old=lastS[i];auto& s=sony[i];
            if(!sonyCaps[i]||!sonyProbe[i].due(now)){old.present=false;continue;}
            s.dwSize=sizeof(s);s.dwFlags=buttonsOnly[i]?JOY_RETURNBUTTONS:JOY_RETURNALL;
            auto status=joyGetPosEx(i,&s);
            if(status!=JOYERR_NOERROR&&!buttonsOnly[i]){
                s={};s.dwSize=sizeof(s);s.dwFlags=JOY_RETURNBUTTONS;
                status=joyGetPosEx(i,&s);
                if(status==JOYERR_NOERROR)buttonsOnly[i]=true;
            }
            sonyProbe[i].result(now,status==JOYERR_NOERROR);
            if(status!=JOYERR_NOERROR){old.present=false;buttonsOnly[i]=false;continue;}
            if(buttonsOnly[i]){
                s.dwXpos=old.x;s.dwYpos=old.y;s.dwZpos=old.z;s.dwRpos=old.r;s.dwUpos=old.u;s.dwVpos=old.v;
            }
            presentS[i]=true;
            if(firstS==UINT32_MAX)firstS=i+4;
            auto moved=[](DWORD a,DWORD b){return a>b?a-b>4096:b-a>4096;};
            if(old.present&&(old.buttons!=s.dwButtons||moved(old.x,s.dwXpos)||moved(old.y,s.dwYpos)||
                moved(old.z,s.dwZpos)||moved(old.r,s.dwRpos)||moved(old.u,s.dwUpos)||moved(old.v,s.dwVpos)))activeS=i+4;
            old={true,0,s.dwButtons,s.dwXpos,s.dwYpos,s.dwZpos,s.dwRpos,s.dwUpos,s.dwVpos};
        }
        SteamControllerSdl::Sample valve[4]{};
        if(steamEnabled)steam.poll(now,valve);
        unsigned firstV=UINT32_MAX,activeV=UINT32_MAX;
        for(unsigned i=0;i<4;++i)if(valve[i].present){
            if(firstV==UINT32_MAX)firstV=i+20;
            if(valve[i].active)activeV=i+20;
        }
        const auto prior=choice.device;
        const bool present=prior<4?presentX[prior]:prior<20?presentS[prior-4]:
            prior<24?valve[prior-20].present&&valve[prior-20].id==steamId:false;
        // A held trigger owns the one shared edge. Steam Input's virtual
        // XInput copy cannot send a second command through another slot.
        if(present&&held){activeX=activeS=activeV=UINT32_MAX;}
        const auto chosen=choice.pick(firstX,firstS,activeX,activeS,present,
            firstV,activeV);
        const uint32_t nextSteamId=chosen>=20&&chosen<24?valve[chosen-20].id:0;
        if(chosen!=device||nextSteamId!=steamId){edge.reset();latch.reset();device=chosen;steamId=nextSteamId;}
        held=0;
        if(device<4)held=latch.sample(xbox[device].Gamepad.bLeftTrigger,xbox[device].Gamepad.bRightTrigger);
        else if(device<20)held=((sony[device-4].dwButtons&JOY_BUTTON7)?1u:0u)|((sony[device-4].dwButtons&JOY_BUTTON8)?2u:0u);
        else if(device<24)held=latch.sample(valve[device-20].left,valve[device-20].right);
        else {edge.reset();latch.reset();return 0;}
        return edge.sample(held,now);
    }
};
}
