// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <setupapi.h>
#include <vector>
#include <string>
#include "SonyTouch.h"
namespace controller_track {
// Process-lifetime reader; never destroy buffers with outstanding I/O.
class SonyTouchReader {
    struct Device{
        HANDLE file=INVALID_HANDLE_VALUE,event=nullptr;OVERLAPPED io{};
        bool pending=false,discard=false;unsigned pid=0;DWORD size=0;uint8_t bytes[78]{};
        std::wstring path;SwipeGesture gesture;
        void closeCompleted(){
            if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
            if(event)CloseHandle(event);
            file=INVALID_HANDLE_VALUE;event=nullptr;pending=discard=false;path.clear();gesture.reset();
        }
        void reset(){gesture.reset();discard=pending;if(file!=INVALID_HANDLE_VALUE)HidD_FlushQueue(file);}
    } devices[4];
    uint64_t last=0,nextScan=0;
    bool wasAllowed=false;
    void discover(){
        bool freeSlot=false;
        for(const auto& d:devices)if(d.file==INVALID_HANDLE_VALUE){freeSlot=true;break;}
        if(!freeSlot)return;
        GUID guid{};HidD_GetHidGuid(&guid);
        HDEVINFO list=SetupDiGetClassDevsW(&guid,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
        if(list==INVALID_HANDLE_VALUE)return;
        std::vector<unsigned char> data;
        for(DWORD i=0;i<128;++i){
            Device* slot=nullptr;for(auto& d:devices)if(d.file==INVALID_HANDLE_VALUE){slot=&d;break;}
            if(!slot)break;
            SP_DEVICE_INTERFACE_DATA iface{};iface.cbSize=sizeof(iface);
            if(!SetupDiEnumDeviceInterfaces(list,nullptr,&guid,i,&iface))break;
            DWORD needed=0;SetupDiGetDeviceInterfaceDetailW(list,&iface,nullptr,0,&needed,nullptr);
            if(needed<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)||needed>8192)continue;
            data.resize(needed);
            auto* detail=reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(data.data());detail->cbSize=sizeof(*detail);
            if(!SetupDiGetDeviceInterfaceDetailW(list,&iface,detail,needed,nullptr,nullptr))continue;
            bool duplicate=false;for(auto& d:devices)if(d.path==detail->DevicePath)duplicate=true;
            if(duplicate)continue;
            HANDLE h=CreateFileW(detail->DevicePath,0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
            if(h==INVALID_HANDLE_VALUE)continue;
            HIDD_ATTRIBUTES attr{};attr.Size=sizeof(attr);
            HIDP_CAPS caps{};PHIDP_PREPARSED_DATA pp=nullptr;
            bool ok=HidD_GetAttributes(h,&attr)&&sonyTouchProduct(attr.VendorID,attr.ProductID)&&HidD_GetPreparsedData(h,&pp);
            if(ok)ok=HidP_GetCaps(pp,&caps)==HIDP_STATUS_SUCCESS&&caps.UsagePage==1&&(caps.Usage==4||caps.Usage==5)&&(caps.InputReportByteLength==64||caps.InputReportByteLength==78);
            if(pp)HidD_FreePreparsedData(pp);
            CloseHandle(h);if(!ok)continue;
            h=CreateFileW(detail->DevicePath,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
            if(h==INVALID_HANDLE_VALUE)continue;
            HANDLE ev=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!ev){CloseHandle(h);continue;}
            slot->file=h;slot->event=ev;slot->pid=attr.ProductID;slot->size=caps.InputReportByteLength;slot->path=detail->DevicePath;
            HidD_SetNumInputBuffers(h,8);HidD_FlushQueue(h);
        }
        SetupDiDestroyDeviceInfoList(list);
    }
public:
    bool hasDevices()const{
        for(const auto& d:devices)if(d.file!=INVALID_HANDLE_VALUE)return true;
        return false;
    }
    void reset(){
        last=0;wasAllowed=false;
        for(auto& d:devices)d.reset();
    }
    int poll(uint64_t now,bool allow){
        if(!last||now-last>200||wasAllowed!=allow)for(auto& d:devices)d.reset();
        last=now;wasAllowed=allow;
        if(!allow)return 0; // No polling or enumeration while playback is ineligible.
        if(now>=nextScan){nextScan=now+5000;discover();}
        int result=0;
        for(auto& d:devices){
            if(d.file==INVALID_HANDLE_VALUE)continue;
            for(unsigned i=0;i<16;++i){
                DWORD got=0;
                if(d.pending){
                    if(!GetOverlappedResult(d.file,&d.io,&got,FALSE)){
                        if(GetLastError()==ERROR_IO_INCOMPLETE)break;
                        d.pending=false;d.closeCompleted();break;
                    }
                    d.pending=false;
                }else{
                    d.io={};d.io.hEvent=d.event;ResetEvent(d.event);
                    if(!ReadFile(d.file,d.bytes,d.size,&got,&d.io)){
                        if(GetLastError()==ERROR_IO_PENDING){d.pending=true;break;}
                        d.closeCompleted();break;
                    }
                }
                if(d.discard){d.discard=false;continue;}
                TouchSample sample{};if(!decodeSonyTouch(d.pid,d.bytes,got,sample))continue;
                if(allow){const int dir=d.gesture.sample(sample,now);if(dir&&!result)result=dir;}
            }
        }
        return result;
    }
};
}
