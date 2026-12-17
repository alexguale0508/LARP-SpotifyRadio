// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstring>
#include <cstdio>
#include "../src/radio-trial/NativeTrackPrompt.h"
#include "../src/radio-trial/ControllerTrackLogic.h"
#include "../src/radio-trial/SonyTouch.h"
#include "../src/radio-trial/ValveTouch.h"
#include "../src/spatial-radio/AudioBlockMath.h"
#include "../src/spatial-radio/RadialKeys.h"
int main(){
    using namespace controller_track;
    static_assert(!folder_radio::fastTrackSampling(false,false));
    static_assert(folder_radio::fastTrackSampling(true,false));
    static_assert(folder_radio::fastTrackSampling(false,true));
    static_assert(folder_radio::fastTrackSampling(true,true));
    folder_radio::RadialKeyEdge radial;
    assert(radial.sample(2,true)==0); // entering while held
    assert(radial.sample(0,true)==0);
    assert(radial.sample(2,true)==2);
    assert(radial.sample(2,true)==0); // held
    assert(radial.sample(4,true)==0); // no release
    assert(radial.sample(0,true)==0);
    assert(radial.sample(6,true)==0); // ambiguous
    assert(radial.sample(2,true)==0);
    assert(radial.sample(0,true)==0);
    assert(radial.sample(4,true)==4);
    assert(radial.sample(0,false)==0);
    assert(radial.sample(1,true)==0); // focus/receiver loss
    assert(radial.sample(0,true)==0);
    assert(radial.sample(1,true)==1);
    assert(radial.sample(0,true)==0);
    assert(radial.sample(8,true)==8);
    assert(radial.sample(0,true)==0);
    assert(radial.sample(16,true)==16);
    char title[192]="Example"; assert(native_track_prompt::prepend(title,true));
    assert(!std::strncmp(title,native_track_prompt::line,sizeof(native_track_prompt::line)-1));
    assert(!std::strcmp(title+sizeof(native_track_prompt::line)-1,"Example"));
    char small[12]="Long title";assert(!native_track_prompt::prepend(small,true));assert(!std::strcmp(small,"Long title"));
    char duplicate[40]="Song - Artist";native_track_prompt::separateArtist(duplicate,"Artist");assert(!std::strcmp(duplicate,"Song"));
    DeviceProbe probe;assert(probe.due(10));probe.result(10,false);
    assert(!probe.due(1009));assert(probe.due(1010));probe.result(1010,true);assert(probe.due(1011));
    probe.result(1011,false);assert(!probe.due(2010));assert(probe.due(2011));
    spotify_radio::BlockSmoothing smoothing;
    constexpr unsigned sizes[]{441,441,882,1,8192,441};
    constexpr float fades[]{30.0f,170.0f,1500.0f};
    for(float fade:fades)for(unsigned frames:sizes){
        smoothing.update(frames,fade);
        const float seconds=frames/44100.0f;
        assert(smoothing.normalization==1.0f-std::exp(-seconds/4.0f));
        assert(smoothing.blend==1.0f-std::exp(-seconds*1000.0f/fade));
    }
    assert(valveController(0x28de,"Steam Controller"));
    assert(valveController(0x28de,"Valve Steam Controller (2026)"));
    assert(!valveController(0x045e,"Steam Controller")&&!valveController(0x28de,nullptr));
    assert(!valveController(0x28de,"USB Receiver"));
    assert(valveDevice(0x28de,"Steam Deck")==ValveDevice::Deck);
    assert(valveDevice(0x28de,"Valve Steam Controller")==ValveDevice::Controller);
    assert(valveDevice(0x045e,"Steam Deck")==ValveDevice::None);
    assert(valvePadSelected(0,0)&&!valvePadSelected(0,1)&&valvePadSelected(1,1));
    assert(valvePadSelected(2,0)&&valvePadSelected(2,1)&&!valvePadSelected(2,2));
    ValveTouchPair pads;
    TouchSample points[2]{};
    bool valid[2]{true,true};
    auto samplePad=[&](unsigned pad,float x,float y){points[pad]={};assert(valveTouchPoint(points[pad],0,x,y));};
    assert(!pads.sample(0,points,valid,100));
    samplePad(0,.8f,.5f);assert(!pads.sample(0,points,valid,120));
    samplePad(0,.3f,.5f);assert(!pads.sample(0,points,valid,200));
    points[0]={};assert(pads.sample(0,points,valid,260)==1);
    samplePad(1,.2f,.5f);assert(!pads.sample(0,points,valid,300));
    samplePad(1,.8f,.5f);assert(!pads.sample(0,points,valid,380));
    points[1]={};assert(!pads.sample(0,points,valid,440));
    assert(!pads.sample(1,points,valid,450));
    samplePad(1,.2f,.5f);assert(!pads.sample(1,points,valid,470));
    samplePad(1,.8f,.5f);assert(!pads.sample(1,points,valid,550));
    points[1]={};assert(pads.sample(1,points,valid,600)==-1);
    pads.reset();assert(!pads.sample(2,points,valid,610));
    samplePad(0,.8f,.5f);samplePad(1,.2f,.5f);assert(!pads.sample(2,points,valid,630));
    samplePad(0,.3f,.5f);samplePad(1,.8f,.5f);assert(!pads.sample(2,points,valid,710));
    points[0]=points[1]={};assert(!pads.sample(2,points,valid,760));
    samplePad(0,.8f,.5f);assert(!pads.sample(0,points,valid,780));
    samplePad(0,.3f,.5f);points[0].clicked=true;assert(!pads.sample(0,points,valid,860));
    points[0]={};assert(!pads.sample(0,points,valid,900));
    assert(!valveTouchPoint(points[0],0,-1,.5f));
    assert(sdlTrigger(-1)==0&&sdlTrigger(0)==0&&sdlTrigger(32767)==255);
    assert(sdlTrigger(16384)==128);
    TriggerLatch steamLatch;
    assert(steamLatch.sample(sdlTrigger(32767),0)==1);
    assert(steamLatch.sample(sdlTrigger(9000),0)==1);
    assert(steamLatch.sample(0,0)==0);
    PadChoice choice;
    assert(choice.pick(UINT32_MAX,UINT32_MAX,UINT32_MAX,UINT32_MAX,false,20)==20);
    assert(choice.pick(0,4,0,UINT32_MAX,true,20,20)==20);
    assert(choice.pick(0,4,0,4,true,20,20)==4);
    assert(choice.pick(0,UINT32_MAX,UINT32_MAX,UINT32_MAX,false)==0);
    TriggerLatch t;assert(t.sample(95,0)==0);assert(t.sample(96,0)==1);assert(t.sample(60,0)==1);assert(t.sample(47,0)==0);
    TrackEdge e;assert(!e.sample(1,10));assert(!e.sample(0,20));assert(!e.sample(0,120));assert(e.sample(1,130)==-1);
    assert(!e.sample(1,140));assert(!e.sample(0,150));assert(!e.sample(0,250));assert(!e.sample(3,260));assert(!e.sample(2,270));
    assert(playbackEligible(true,true,false,false,false,true,false,false,false,false));
    assert(playbackEligible(false,true,true,false,false,true,false,false,false,false));
    assert(playbackEligible(false,false,false,true,true,true,false,false,false,false));
    assert(!playbackEligible(false,false,false,true,false,true,false,false,false,false));
    assert(!playbackEligible(true,true,false,false,false,true,false,false,true,false));
    assert(sonyTouchProduct(0x054c,0x0df2));assert(!sonyTouchProduct(0x045e,0x0df2));
    // Independent bitwise CRC oracle and corrupted Bluetooth report.
    uint8_t bluetooth[78]{};
    bluetooth[0]=0x31;
    bluetooth[34]=0x80;bluetooth[38]=0x80;
    uint32_t crc=0xffffffffu;
    auto byte=[&](uint8_t value){crc^=value;for(unsigned bit=0;bit<8;++bit)
        crc=(crc>>1)^((crc&1)?0xedb88320u:0u);};
    byte(0xa1);for(unsigned i=0;i<74;++i)byte(bluetooth[i]);
    for(unsigned i=0;i<4;++i)bluetooth[74+i]=static_cast<uint8_t>((~crc)>>(8*i));
    assert(touchCrc(bluetooth,sizeof(bluetooth)));
    TouchSample bt{};assert(decodeSonyTouch(0x0df2,bluetooth,sizeof(bluetooth),bt)&&bt.count==0);
    bluetooth[12]^=1;assert(!touchCrc(bluetooth,sizeof(bluetooth)));
    assert(!decodeSonyTouch(0x0df2,bluetooth,sizeof(bluetooth),bt));
    assert(!touchCrc(nullptr,0)&&!touchCrc(bluetooth,3));
    uint8_t report[64]{};report[0]=1;report[33]=7;report[34]=0xdc;report[35]=0x05;report[36]=0x19;report[37]=0x80;
    TouchSample a{};assert(decodeSonyTouch(0x0df2,report,64,a)&&a.count==1&&a.x==1500&&a.y==400);
    SwipeGesture g;assert(!g.sample({},100));assert(!g.sample({1,7,1500,400,false},120));
    assert(!g.sample({1,7,900,400,false},200));assert(g.sample({},260)==1);
    assert(!g.sample({1,7,400,400,false},300));assert(!g.sample({1,7,1000,400,false},380));assert(g.sample({},440)==-1);
    puts("Native action formatting, input latch, device retry, audio coefficients, playback gate and Sony swipe fixtures passed.");
}
