// Exercise the production openProcessCapture call, replacing only the OS API.
// The Windows activation contract is checked without a real audio endpoint.
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <roapi.h>
#include <wrl.h>
#include <cstdio>
#include <thread>
static HRESULT WINAPI checkActivation(LPCWSTR, REFIID, PROPVARIANT*,
    IActivateAudioInterfaceCompletionHandler*, IActivateAudioInterfaceAsyncOperation**);
#define ActivateAudioInterfaceAsync checkActivation
#define main spatialHelperMain
#include "../src/spatial-radio/SpatialAudio.cpp"
#undef main
#undef ActivateAudioInterfaceAsync

static constexpr HRESULT illegalCall = static_cast<HRESULT>(0x8000000e);
static bool callbackEntered = false;
static bool paramsOK = false;
static HRESULT agileStatus = E_PENDING, marshalStatus = E_PENDING;

// Sentinel returned only after the real completion handler calls GetActivateResult.
static constexpr HRESULT reachedResult = HRESULT_FROM_WIN32(ERROR_CANCELLED);
struct TestOperation final : IActivateAudioInterfaceAsyncOperation {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetActivateResult(HRESULT* result, IUnknown** client) override {
        callbackEntered = true;
        *result = reachedResult;
        *client = nullptr;
        return S_OK;
    }
};

static HRESULT WINAPI checkActivation(LPCWSTR device, REFIID iid, PROPVARIANT* params,
       IActivateAudioInterfaceCompletionHandler* handler, IActivateAudioInterfaceAsyncOperation**) {
    ComPtr<IAgileObject> agile;
    ComPtr<IMarshal> marshal;
    agileStatus = handler->QueryInterface(IID_PPV_ARGS(&agile));
    marshalStatus = handler->QueryInterface(IID_PPV_ARGS(&marshal));
    if (FAILED(agileStatus) || FAILED(marshalStatus)) return illegalCall;
    ComPtr<IUnknown> identity, other;
    if (FAILED(handler->QueryInterface(IID_PPV_ARGS(&identity))) ||
        FAILED(agile->QueryInterface(IID_PPV_ARGS(&other))) || identity.Get()!=other.Get()) return E_UNEXPECTED;
    const DWORD expected[] = {1, GetCurrentProcessId(), 0};
    paramsOK = wcscmp(device, L"VAD\\Process_Loopback")==0 && iid==__uuidof(IAudioClient) &&
        params && params->vt==VT_BLOB && params->blob.cbSize==sizeof(expected) &&
        !memcmp(params->blob.pBlobData, expected, sizeof(expected));
    if (!paramsOK) return E_INVALIDARG;
    std::thread worker([handler] {
        TestOperation op;
        handler->ActivateCompleted(&op);
    });
    worker.join();
    return S_OK;
}

static int level(int mode, float volume) {
    ytmusic_radio::SpatialSettings config;
    config.radioVolume=volume;
    config.interior=0.277f;config.exterior=0.234f;
    config.targetRms=0;
    ytmusic_radio::SpatialProcessor processor(config);
    std::array<short,882> in{},out{};
    in.fill(10000);
    for(int block=0;block<200;block++)processor.render(in.data(),out.data(),441,{1,1},mode);
    return out[880];
}
int main() {
    for(int mode : {0,1,3,5}){
        int normal=level(mode,1);
        for(int pct : {0,1,50,100,137,200}){
            int result=level(mode,pct/100.0f);
            if(normal<=0 || std::abs(result-normal*pct/100.0f)>2 || (pct==0 && result!=0))return 8;
        }
        std::printf("mode=%d mute=%d normal=%d boosted=%d PASS\n",mode,level(mode,0),normal,level(mode,2));
    }
    std::printf("Simulated OS contract: expect 800704c7 from the test callback after activation.\n");
    const HRESULT init = RoInitialize(RO_INIT_MULTITHREADED);
    if (FAILED(init)) return 2;
    ComPtr<IAudioClient> capture;
    const auto hr = openProcessCapture(GetCurrentProcessId(), capture);
    RoUninitialize();
    const bool pass = hr==reachedResult && paramsOK && callbackEntered && !capture;
    std::printf("IAgileObject=%08lx IMarshal=%08lx callback=%d %s\n",
        agileStatus, marshalStatus, callbackEntered, pass ? "PASS" : "FAIL");
    if (!pass) std::printf("activation hr=%08lx capture=%d\n", hr, capture.Get()!=nullptr);
    return pass ? 0 : 1;
}
