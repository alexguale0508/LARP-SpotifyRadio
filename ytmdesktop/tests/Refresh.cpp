// Portable fixture. Run with bash tests/refresh.sh from the source folder.
#include <cassert>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>
using LONG=long;
using ULONGLONG=unsigned long long;
ULONGLONG clockMs=1000;
auto GetTickCount64(){return clockMs;}
struct DesktopBridge { LONG sequence; } bridge{2};
void logLine(const char*){}
LONG bridgeSequence(){return bridge.sequence;}
std::string drawnTitle,drawnArtist,cachedTitle,cachedArtist;
bool cachedMenu=false;
void originalPass(uintptr_t);
constexpr int textCapacity=192, screenId=10, mediaTitle=11, songTitle=12, artistName=13, radioOffStyle=20;
constexpr uintptr_t gameBase=1000,textClass=100;
constexpr char ytMusicLabel[]="YouTube Music";
bool settingText=false;
std::atomic<bool> receiverOff{false};
std::atomic<uint32_t> mediaIndex{0},titleIndex{1},artistIndex{2};
enum class UiEvent {LayoutSeen,LayoutRegistry,LayoutLabel,LayoutWidgets,LayoutStyle,LayoutMetadata};
void traceUi(UiEvent,LONG,const char*){}
template<class T>bool read(uintptr_t p,T& out){std::memcpy(&out,(void*)p,sizeof(T));return true;}
template<class T>void put(uintptr_t p,T val){std::memcpy((void*)p,&val,sizeof(val));}
char ctx[0x1300]{},widgets[3][512]{};
uintptr_t ids[3]{};
std::string label="WKTT",title,artist;
void originalPass(uintptr_t context){
    if(context==(uintptr_t)ctx){drawnTitle=cachedMenu?cachedTitle:title;drawnArtist=cachedMenu?cachedArtist:artist;}
}
bool rawEquals(uintptr_t id,const char* s,bool=false){return (id==ids[0]?label:id==ids[1]?title:artist)==s;}
bool isStockWkttLabel(uintptr_t){return label=="WKTT";}
bool readMetadata(bool song,char* out,LONG seq){
    if(seq!=bridge.sequence)return false;
    std::sprintf(out,"%s%ld",song?"Track":"Artist",seq);return true;
}
int writes=0,rawNotices=0,textNotices=0;
uintptr_t refreshingWidget=0;
bool sawRawUpdate=false,autoNotify=false;
constexpr uint32_t textProperty=41,rawProperty=42;
void original(uintptr_t id,const uint32_t* property){
    assert(settingText && refreshingWidget==id);
    if(*property==textProperty){++textNotices;return;}
    assert(*property==rawProperty);
    ++rawNotices;
    if(id==ids[1])cachedTitle=title;else cachedArtist=artist;
}
void setRaw(uintptr_t id,const char* value){
    if(!rawEquals(id,value)){(id==ids[1]?title:artist)=value;++writes;}
    if(autoNotify){sawRawUpdate=true;original(id,&rawProperty);}
}
#include "refresh-under-test.h"
int main(){
    uintptr_t context=(uintptr_t)ctx;
    put(context+0x12e4,3u);put(context+0x12e8,(uintptr_t)ids);
    for(unsigned i=0;i<3;++i){
        ids[i]=(uintptr_t)widgets[i];put(ids[i],gameBase+textClass);
        put(ids[i]+0x80,screenId);put(ids[i]+0x130,i);put(ids[i]+0x134,mediaTitle+i);
    }
    auto tick=[&](bool enabled){clockMs+=110;queueTrackChange(bridge,enabled);layoutPass(context);};
    tick(false);assert(!writes);
    tick(true);assert(title=="Track2" && artist=="Artist2");
    label=ytMusicLabel;bridge.sequence=4;tick(true);assert(title=="Track4" && artist=="Artist4");
    title=artist="";menuRebound=true;tick(true);assert(title=="Track4" && artist=="Artist4");
    title="old";clockMs+=500;tick(true);assert(title=="Track4" && writes==7);
    clockMs+=500;tick(true);assert(writes==7);
    label="Other";bridge.sequence=6;tick(true);assert(writes==7);
    label=ytMusicLabel;receiverOff=true;tick(false);assert(writes==7);
    receiverOff=false;tick(true);assert(title=="Track6" && artist=="Artist6");
    bridge.sequence=7;tick(true);assert(writes==9);
    bridge.sequence=8;put(ids[1]+0x134,0);tick(true);assert(writes==9);
    put(ids[1]+0x134,songTitle);clockMs+=250;tick(true);assert(title=="Track8" && artist=="Artist8");
    char unrelated[0x1300]{};
    bridge.sequence=10;
    queueTrackChange(bridge,true);
    layoutPass((uintptr_t)unrelated);
    layoutPass(context);
    assert(title=="Track10" && artist=="Artist10");
    titleIndex=99;artistIndex=98;bridge.sequence=12;tick(true);
    assert(title=="Track12" && artist=="Artist12");
    put(ids[1]+0x12c,radioOffStyle);bridge.sequence=14;tick(true);
    assert(title=="Track12" && artist=="Artist12");
    put(ids[1]+0x12c,0);clockMs+=250;tick(true);
    assert(title=="Track14" && artist=="Artist14");
    // Hold the selector open: no gameplay tick, no label notification, no rebind.
    bridge.sequence=16;
    layoutPass(context);
    assert(drawnTitle=="Track16" && drawnArtist=="Artist16");
    bridge.sequence=17;layoutPass(context);
    assert(drawnTitle=="Track16" && drawnArtist=="Artist16");
    bridge.sequence=18;layoutPass(context);
    assert(drawnTitle=="Track18" && drawnArtist=="Artist18");
    label="Other";bridge.sequence=20;layoutPass(context);
    assert(drawnTitle=="Track18" && drawnArtist=="Artist18");
    label=ytMusicLabel;receiverOff=true;bridge.sequence=22;layoutPass(context);
    assert(drawnTitle=="Track18" && drawnArtist=="Artist18");
    queueTrackChange(bridge,false);receiverOff=false;previewSlot=0;mediaIndex=98;
    layoutPass(context);
    assert(drawnTitle=="Track22" && drawnArtist=="Artist22");
    previewSlot=UINT32_MAX;bridge.sequence=24;layoutPass(context);
    assert(drawnTitle=="Track22" && drawnArtist=="Artist22");
    puts("Held-open selector: same-frame display, no gameplay tick, consecutive skips, incomplete snapshot, different station and mute PASS");
    mediaIndex=0;previewSlot=0;put(context+0x12e4,2u);
    for(int i=26;i<=36;i+=2){
        bridge.sequence=i;layoutPass(context);
        assert(drawnTitle=="Track"+std::to_string(i)+" - Artist"+std::to_string(i));
    }
    put(context+0x12e4,3u);clockMs+=300;layoutPass(context);
    assert(drawnTitle=="Track36" && drawnArtist=="Artist36");
    puts("Six held-open updates without artist widget and return to two fields PASS");
    cachedMenu=true;cachedTitle=title;cachedArtist=artist;
    put(context+0x12e4,2u);
    bridge.sequence=38;layoutPass(context);
    assert(title=="Track38 - Artist38");
    assert(drawnTitle=="Track38 - Artist38");
    put(context+0x12e4,3u);
    bridge.sequence=40;layoutPass(context);
    assert(drawnTitle=="Track40" && drawnArtist=="Artist40");
    const auto before=rawNotices;
    clockMs+=500;layoutPass(context);
    assert(rawNotices==before);
    autoNotify=true;bridge.sequence=42;layoutPass(context);
    assert(rawNotices==before+2 && textNotices==rawNotices);
    assert(drawnTitle=="Track42" && drawnArtist=="Artist42");
    assert(!settingText && !refreshingWidget);
    puts("Cached display: combined and split, no double dispatch, unchanged track bypass PASS");
    puts("Unrelated layout first, stale slot recovery, off style guard PASS");
    puts("Initial tune, skip, reopen, overwrite, unchanged, other station, off, odd sequence, missing widgets PASS");
}
