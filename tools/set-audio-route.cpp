// set-audio-route.cpp — LARP-SpotifyRadio helper: mute render endpoints and assign
// per-app output routes, using the same internal AudioPolicyConfig ABI the mod uses
// (see src/spatial-radio/AudioRouting.h, as catalogued by EarTrumpet).
//
// Usage:
//   set-audio-route.exe list
//   set-audio-route.exe sessions
//   set-audio-route.exe mute <endpointId> <0|1>
//   set-audio-route.exe route   <pid|image.exe> <endpointId>
//   set-audio-route.exe show    <pid|image.exe>
//   set-audio-route.exe unroute <pid|image.exe>

#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>
#include <roapi.h>
#include <winstring.h>
#include <tlhelp32.h>
#include <string>
#include <vector>
#include <cstdio>
#include <cwchar>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {

using FnCreateString = HRESULT(WINAPI*)(LPCWSTR, UINT32, HSTRING*);
using FnDeleteString = void(WINAPI*)(HSTRING);
using FnRawBuffer = LPCWSTR(WINAPI*)(HSTRING, UINT32*);
using FnActivationFactory = HRESULT(WINAPI*)(HSTRING, REFIID, void**);
FnCreateString pCreateString = nullptr;
FnDeleteString pDeleteString = nullptr;
FnRawBuffer pRawBuffer = nullptr;
FnActivationFactory pActivationFactory = nullptr;

bool loadCombase() {
    HMODULE module = GetModuleHandleW(L"combase.dll");
    if (!module) module = LoadLibraryW(L"combase.dll");
    if (!module) return false;
    pCreateString = reinterpret_cast<FnCreateString>(GetProcAddress(module, "WindowsCreateString"));
    pDeleteString = reinterpret_cast<FnDeleteString>(GetProcAddress(module, "WindowsDeleteString"));
    pRawBuffer = reinterpret_cast<FnRawBuffer>(GetProcAddress(module, "WindowsGetStringRawBuffer"));
    pActivationFactory = reinterpret_cast<FnActivationFactory>(GetProcAddress(module, "RoGetActivationFactory"));
    return pCreateString && pDeleteString && pRawBuffer && pActivationFactory;
}

std::wstring hstringToW(HSTRING handle) {
    if (!handle) return {};
    UINT32 length = 0;
    const wchar_t* text = pRawBuffer(handle, &length);
    return text ? std::wstring(text, length) : std::wstring();
}

HSTRING wToH(const std::wstring& text) {
    if (text.empty()) return nullptr;
    HSTRING handle = nullptr;
    if (FAILED(pCreateString(text.c_str(), static_cast<UINT32>(text.size()), &handle))) return nullptr;
    return handle;
}

std::wstring endpointId(IMMDevice* device) {
    LPWSTR id = nullptr;
    if (FAILED(device->GetId(&id))) return {};
    std::wstring result(id);
    CoTaskMemFree(id);
    return result;
}

std::wstring friendlyName(IMMDevice* device) {
    ComPtr<IPropertyStore> store;
    if (FAILED(device->OpenPropertyStore(STGM_READ, &store))) return {};
    PROPVARIANT value{};
    if (FAILED(store->GetValue(PKEY_Device_FriendlyName, &value))) return {};
    std::wstring result = value.vt == VT_LPWSTR ? value.pwszVal : L"";
    PropVariantClear(&value);
    return result;
}

bool readMute(IMMDevice* device, bool& mute) {
    ComPtr<IAudioEndpointVolume> volume;
    if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
            reinterpret_cast<void**>(volume.GetAddressOf())))) return false;
    BOOL value = FALSE;
    if (FAILED(volume->GetMute(&value))) return false;
    mute = value != FALSE;
    return true;
}

bool writeMute(IMMDevice* device, bool mute) {
    ComPtr<IAudioEndpointVolume> volume;
    if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
            reinterpret_cast<void**>(volume.GetAddressOf())))) return false;
    return SUCCEEDED(volume->SetMute(mute, nullptr));
}

// Internal WinRT app-routing ABI, as catalogued by EarTrumpet (same GUIDs/slots as the mod).
struct Policy {
    ComPtr<IUnknown> api;

    bool activate() {
        HSTRING name = wToH(L"Windows.Media.Internal.AudioPolicyConfig");
        if (!name) return false;
        constexpr GUID current{0xab3d4648, 0xe242, 0x459f, {0xb0, 0x2f, 0x54, 0x1c, 0x70, 0x30, 0x63, 0x24}};
        constexpr GUID older{0x2a59116d, 0x6c4f, 0x45e0, {0xa7, 0x4f, 0x70, 0x7e, 0x3f, 0xef, 0x92, 0x58}};
        HRESULT result = pActivationFactory(name, current, reinterpret_cast<void**>(api.GetAddressOf()));
        if (FAILED(result)) {
            if (api) { api.Reset(); }
            result = pActivationFactory(name, older, reinterpret_cast<void**>(api.GetAddressOf()));
        }
        pDeleteString(name);
        return SUCCEEDED(result) && api;
    }

    // El objeto internoAudioPolicyConfig crashea al liberarse; filtrar la fabrica es inocuo
    // en un proceso de vida corta.
    void detach() { api.Detach(); }

    // vtable slots 26/25, as used by AudioRouting.h get()/set().
    bool getRoute(DWORD pid, int role, std::wstring& route) {
        using Get = HRESULT(STDMETHODCALLTYPE*)(IUnknown*, DWORD, int, int, HSTRING*);
        HSTRING value = nullptr;
        auto table = *reinterpret_cast<void***>(api.Get());
        HRESULT result = reinterpret_cast<Get>(table[26])(api.Get(), pid, 0 /*eRender*/, role, &value);
        if (SUCCEEDED(result)) route = hstringToW(value);
        pDeleteString(value);
        return SUCCEEDED(result);
    }

    bool setRoute(DWORD pid, int role, const std::wstring& route) {
        using Set = HRESULT(STDMETHODCALLTYPE*)(IUnknown*, DWORD, int, int, HSTRING);
        HSTRING value = wToH(route);
        if (!route.empty() && !value) return false;
        auto table = *reinterpret_cast<void***>(api.Get());
        HRESULT result = reinterpret_cast<Set>(table[25])(api.Get(), pid, 0 /*eRender*/, role, value);
        pDeleteString(value);
        return SUCCEEDED(result);
    }
};

std::wstring policyEndpoint(const std::wstring& id) {
    return LR"(\\?\SWD#MMDEVAPI#)" + id + L"#{e6327cad-dcec-4949-ae8a-991e976a79d2}";
}

const wchar_t* roleName(int role) {
    switch (role) {
        case 0: return L"Console";
        case 1: return L"Multimedia";
        case 2: return L"Communications";
        default: return L"?";
    }
}

std::wstring processImageName(DWORD pid) {
    wchar_t image[MAX_PATH]{};
    DWORD size = ARRAYSIZE(image);
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    const BOOL found = QueryFullProcessImageNameW(process, 0, image, &size);
    CloseHandle(process);
    if (!found) return {};
    const wchar_t* slash = wcsrchr(image, L'\\');
    return slash ? slash + 1 : image;
}

std::vector<DWORD> findProcesses(const std::wstring& target) {
    std::vector<DWORD> pids;
    wchar_t* end = nullptr;
    const long numeric = std::wcstol(target.c_str(), &end, 10);
    const bool byPid = !target.empty() && end && *end == L'\0' && numeric > 0;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return pids;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        if (byPid) {
            if (static_cast<DWORD>(numeric) == entry.th32ProcessID) pids.push_back(entry.th32ProcessID);
        } else if (!_wcsicmp(entry.szExeFile, target.c_str())) {
            pids.push_back(entry.th32ProcessID);
        }
    }
    CloseHandle(snapshot);
    return pids;
}

int cmdList(IMMDeviceEnumerator& devices) {
    ComPtr<IMMDeviceCollection> collection;
    UINT count = 0;
    if (FAILED(devices.EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)) ||
        FAILED(collection->GetCount(&count))) {
        std::printf("enumerate failed\n");
        return 1;
    }
    std::wstring defaults[3];
    for (int role = 0; role < 3; ++role) {
        ComPtr<IMMDevice> device;
        if (SUCCEEDED(devices.GetDefaultAudioEndpoint(eRender, static_cast<ERole>(role), &device)))
            defaults[role] = endpointId(device.Get());
    }
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        if (FAILED(collection->Item(i, &device))) continue;
        const auto id = endpointId(device.Get());
        bool mute = false;
        readMute(device.Get(), mute);
        std::wstring which;
        for (int role = 0; role < 3; ++role)
            if (!defaults[role].empty() && id == defaults[role]) {
                if (!which.empty()) which += L",";
                which += roleName(role);
            }
        std::printf("%ls | %ls | mute=%d | default=%ls\n", friendlyName(device.Get()).c_str(),
                    id.c_str(), mute, which.empty() ? L"-" : which.c_str());
    }
    return 0;
}

int cmdSessions(IMMDeviceEnumerator& devices) {
    ComPtr<IMMDeviceCollection> collection;
    UINT count = 0;
    if (FAILED(devices.EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)) ||
        FAILED(collection->GetCount(&count))) {
        std::printf("enumerate failed\n");
        return 1;
    }
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        if (FAILED(collection->Item(i, &device))) continue;
        ComPtr<IAudioSessionManager2> manager;
        if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                reinterpret_cast<void**>(manager.GetAddressOf())))) continue;
        ComPtr<IAudioSessionEnumerator> sessions;
        if (FAILED(manager->GetSessionEnumerator(&sessions))) continue;
        int total = 0;
        if (FAILED(sessions->GetCount(&total))) continue;
        for (int s = 0; s < total; ++s) {
            ComPtr<IAudioSessionControl> session;
            ComPtr<IAudioSessionControl2> control;
            if (FAILED(sessions->GetSession(s, &session)) || FAILED(session.As(&control))) continue;
            AudioSessionState state{};
            if (FAILED(session->GetState(&state))) continue;
            DWORD pid = 0;
            control->GetProcessId(&pid);
            std::printf("%ls | pid=%lu | state=%d | %ls\n", friendlyName(device.Get()).c_str(), pid,
                        static_cast<int>(state), processImageName(pid).c_str());
        }
    }
    return 0;
}

IMMDevice* findDevice(IMMDeviceEnumerator& devices, const std::wstring& id) {
    IMMDevice* device = nullptr;
    if (FAILED(devices.GetDevice(id.c_str(), &device))) return nullptr;
    return device;
}

int cmdMute(IMMDeviceEnumerator& devices, const std::wstring& id, const wchar_t* value) {
    const bool mute = value && value[0] == L'1';
    ComPtr<IMMDevice> device = findDevice(devices, id);
    if (!device) {
        std::printf("unknown endpoint: %ls\n", id.c_str());
        return 1;
    }
    if (!writeMute(device.Get(), mute)) {
        std::printf("SetMute failed\n");
        return 1;
    }
    bool now = false;
    readMute(device.Get(), now);
    std::printf("%ls -> mute=%d (verified=%d)\n", friendlyName(device.Get()).c_str(), mute, now);
    return now == mute ? 0 : 1;
}

int cmdRoute(IMMDeviceEnumerator& devices, Policy& policy, const std::wstring& target,
             const std::wstring& endpoint, bool remove) {
    ComPtr<IMMDevice> device = findDevice(devices, endpoint);
    if (!device) {
        std::printf("unknown endpoint: %ls\n", endpoint.c_str());
        return 1;
    }
    const std::wstring route = remove ? std::wstring() : policyEndpoint(endpoint);
    const auto pids = findProcesses(target);
    if (pids.empty()) {
        std::printf("no process matches: %ls\n", target.c_str());
        return 1;
    }
    int failures = 0;
    for (const DWORD pid : pids) {
        for (int role = 0; role < 3; ++role) {
            std::wstring before;
            policy.getRoute(pid, role, before);
            if (!policy.setRoute(pid, role, route)) {
                std::printf("pid=%lu %ls set failed\n", pid, roleName(role));
                ++failures;
                continue;
            }
            std::wstring after;
            policy.getRoute(pid, role, after);
            std::printf("pid=%lu %ls: %ls -> %ls\n", pid, roleName(role),
                        before.empty() ? L"(default)" : before.c_str(),
                        after.empty() ? L"(default)" : after.c_str());
        }
    }
    policy.detach();
    return failures ? 1 : 0;
}

int cmdShow(IMMDeviceEnumerator& devices, Policy& policy, const std::wstring& target) {
    const auto pids = findProcesses(target);
    if (pids.empty()) {
        std::printf("no process matches: %ls\n", target.c_str());
        return 1;
    }
    for (const DWORD pid : pids) {
        for (int role = 0; role < 3; ++role) {
            std::wstring route;
            if (!policy.getRoute(pid, role, route)) {
                std::printf("pid=%lu %ls get failed\n", pid, roleName(role));
                continue;
            }
            std::printf("pid=%lu %ls: %ls\n", pid, roleName(role),
                        route.empty() ? L"(default)" : route.c_str());
        }
    }
    policy.detach();
    return 0;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) {
        std::printf("usage: set-audio-route.exe list|sessions|mute <id> <0|1>|route|show|unroute <pid|image.exe> [endpointId]\n");
        return 1;
    }
    if (!loadCombase()) {
        std::printf("combase WinRT string/activation API missing\n");
        return 2;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 2;
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&enumerator)))) {
        CoUninitialize();
        return 2;
    }
    const std::wstring command(argv[1]);
    int result = 1;
    if (command == L"list") {
        result = cmdList(*enumerator.Get());
    } else if (command == L"sessions") {
        result = cmdSessions(*enumerator.Get());
    } else if (command == L"mute" && argc == 4) {
        result = cmdMute(*enumerator.Get(), argv[2], argv[3]);
    } else if ((command == L"route" || command == L"unroute") && argc == 4) {
        Policy policy;
        if (!policy.activate()) {
            std::printf("AudioPolicyConfig activation failed\n");
            result = 2;
        } else {
            result = cmdRoute(*enumerator.Get(), policy, argv[2], argv[3], command == L"unroute");
        }
    } else if (command == L"show" && argc == 3) {
        Policy policy;
        if (!policy.activate()) {
            std::printf("AudioPolicyConfig activation failed\n");
            result = 2;
        } else {
            result = cmdShow(*enumerator.Get(), policy, argv[2]);
        }
    } else {
        std::printf("usage: set-audio-route.exe list|sessions|mute <id> <0|1>|route|show|unroute <pid|image.exe> [endpointId]\n");
        result = 1;
    }
    enumerator.Reset();
    CoUninitialize();
    return result;
}